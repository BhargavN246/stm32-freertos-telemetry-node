"""Binary and CSV telemetry protocol codec matching firmware/core/telemetry_protocol.c."""

from __future__ import annotations

from dataclasses import dataclass
import struct
from typing import List, Optional

SYNC_BYTES = b"\xAA\x55"
MSG_TYPE_SAMPLE = 0x01
PAYLOAD_LEN = 15
HEADER_SIZE = 4
CRC_SIZE = 2
FRAME_SIZE = HEADER_SIZE + PAYLOAD_LEN + CRC_SIZE  # 21 bytes

FLAG_ACCEL_FAULT = 1 << 0
FLAG_TEMP_FAULT = 1 << 1
FLAG_RB_HIGH_WATER = 1 << 2
FLAG_ANOMALY_ALERT = 1 << 3
FLAG_BURST_MODE = 1 << 4

_PAYLOAD_STRUCT = struct.Struct("<IHhhhHB")
_CRC_STRUCT = struct.Struct("<H")


def crc16_ccitt_false(data: bytes) -> int:
    """CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF). Check vector '123456789' -> 0x29B1."""
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


@dataclass(frozen=True)
class TelemetrySample:
    """Decoded multi-sensor sample from the STM32 edge node."""

    timestamp_ms: int
    seq: int
    accel_x_mg: int
    accel_y_mg: int
    accel_z_mg: int
    temp_centi_c: int
    flags: int = 0

    @property
    def accel_x_g(self) -> float:
        return self.accel_x_mg / 1000.0

    @property
    def accel_y_g(self) -> float:
        return self.accel_y_mg / 1000.0

    @property
    def accel_z_g(self) -> float:
        return self.accel_z_mg / 1000.0

    @property
    def accel_mag_g(self) -> float:
        return (self.accel_x_g ** 2 + self.accel_y_g ** 2 + self.accel_z_g ** 2) ** 0.5

    @property
    def temp_c(self) -> float:
        return self.temp_centi_c / 100.0

    @property
    def flag_names(self) -> List[str]:
        names: List[str] = []
        if self.flags & FLAG_ACCEL_FAULT:
            names.append("ACCEL_FAULT")
        if self.flags & FLAG_TEMP_FAULT:
            names.append("TEMP_FAULT")
        if self.flags & FLAG_RB_HIGH_WATER:
            names.append("RB_HIGH_WATER")
        if self.flags & FLAG_ANOMALY_ALERT:
            names.append("EDGE_ANOMALY")
        if self.flags & FLAG_BURST_MODE:
            names.append("BURST")
        return names


def encode_binary_frame(sample: TelemetrySample) -> bytes:
    """Encode a TelemetrySample into a 21-byte CRC-16 protected binary frame."""
    header = bytes((SYNC_BYTES[0], SYNC_BYTES[1], MSG_TYPE_SAMPLE, PAYLOAD_LEN))
    payload = _PAYLOAD_STRUCT.pack(
        sample.timestamp_ms & 0xFFFFFFFF,
        sample.seq & 0xFFFF,
        sample.accel_x_mg,
        sample.accel_y_mg,
        sample.accel_z_mg,
        sample.temp_centi_c,
        sample.flags & 0xFF,
    )
    body = header[2:] + payload
    crc = crc16_ccitt_false(body)
    return header + payload + _CRC_STRUCT.pack(crc)


def decode_binary_frame(frame: bytes) -> Optional[TelemetrySample]:
    """Validate and decode a complete 21-byte binary frame."""
    if len(frame) != FRAME_SIZE:
        return None
    if frame[0:2] != SYNC_BYTES or frame[2] != MSG_TYPE_SAMPLE or frame[3] != PAYLOAD_LEN:
        return None

    expected_crc = crc16_ccitt_false(frame[2 : HEADER_SIZE + PAYLOAD_LEN])
    (received_crc,) = _CRC_STRUCT.unpack_from(frame, HEADER_SIZE + PAYLOAD_LEN)
    if expected_crc != received_crc:
        return None

    ts, seq, ax, ay, az, temp_cc, flags = _PAYLOAD_STRUCT.unpack_from(frame, HEADER_SIZE)
    return TelemetrySample(
        timestamp_ms=ts,
        seq=seq,
        accel_x_mg=ax,
        accel_y_mg=ay,
        accel_z_mg=az,
        temp_centi_c=temp_cc,
        flags=flags,
    )


def encode_csv_line(sample: TelemetrySample) -> bytes:
    """Encode a sample into $TLM,...,*XX\\r\\n ASCII format."""
    body = (
        f"TLM,{sample.timestamp_ms},{sample.seq},"
        f"{sample.accel_x_mg},{sample.accel_y_mg},{sample.accel_z_mg},"
        f"{sample.temp_centi_c},{sample.flags}"
    )
    xor_cs = 0
    for ch in body.encode("ascii"):
        xor_cs ^= ch
    return f"${body}*{xor_cs:02X}\r\n".encode("ascii")


def decode_csv_line(line: str) -> Optional[TelemetrySample]:
    """Validate and decode a $TLM,...*XX ASCII sentence."""
    text = line.strip()
    if not text.startswith("$") or "*" not in text:
        return None
    body, checksum_hex = text[1:].rsplit("*", 1)
    if len(checksum_hex) != 2:
        return None
    try:
        received = int(checksum_hex, 16)
    except ValueError:
        return None

    expected = 0
    for ch in body.encode("ascii", errors="ignore"):
        expected ^= ch
    if expected != received:
        return None

    parts = body.split(",")
    if len(parts) != 8 or parts[0] != "TLM":
        return None
    try:
        return TelemetrySample(
            timestamp_ms=int(parts[1]),
            seq=int(parts[2]),
            accel_x_mg=int(parts[3]),
            accel_y_mg=int(parts[4]),
            accel_z_mg=int(parts[5]),
            temp_centi_c=int(parts[6]),
            flags=int(parts[7]),
        )
    except ValueError:
        return None


@dataclass
class ParserStats:
    frames_ok: int = 0
    crc_errors: int = 0
    resync_bytes: int = 0
    dropped_packets: int = 0
    last_seq: Optional[int] = None


class BinaryStreamParser:
    """Stateful streaming parser for noisy or fragmented UART byte streams."""

    def __init__(self) -> None:
        self._buf = bytearray()
        self.stats = ParserStats()

    def feed(self, chunk: bytes) -> List[TelemetrySample]:
        """Consume arbitrary incoming bytes and return all valid decoded samples."""
        if not chunk:
            return []
        self._buf.extend(chunk)
        samples: List[TelemetrySample] = []

        while True:
            sync_idx = self._buf.find(SYNC_BYTES)
            if sync_idx == -1:
                # Retain trailing 0xAA in case sync splits across read boundaries
                if self._buf and self._buf[-1] == SYNC_BYTES[0]:
                    dropped = len(self._buf) - 1
                    del self._buf[:-1]
                else:
                    dropped = len(self._buf)
                    self._buf.clear()
                self.stats.resync_bytes += dropped
                break

            if sync_idx > 0:
                self.stats.resync_bytes += sync_idx
                del self._buf[:sync_idx]

            if len(self._buf) < FRAME_SIZE:
                break

            candidate = bytes(self._buf[:FRAME_SIZE])
            sample = decode_binary_frame(candidate)
            if sample is None:
                # False sync or bit flip; skip sync start byte and re-search
                self.stats.crc_errors += 1
                del self._buf[:1]
                continue

            del self._buf[:FRAME_SIZE]
            self._track_sequence(sample.seq)
            self.stats.frames_ok += 1
            samples.append(sample)

        return samples

    def _track_sequence(self, seq: int) -> None:
        if self.stats.last_seq is not None:
            delta = (seq - self.stats.last_seq) & 0xFFFF
            if delta > 1:
                self.stats.dropped_packets += delta - 1
        self.stats.last_seq = seq

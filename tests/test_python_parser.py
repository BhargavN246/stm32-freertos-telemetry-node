"""Unit tests for the Python telemetry codec, streaming parser, anomaly detector, and simulator."""

from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "python"))

from anomaly_detector import AnomalyDetector, AnomalyThresholds  # noqa: E402
from serial_visualizer import TelemetrySession  # noqa: E402
from simulator import TelemetrySimulator  # noqa: E402
from telemetry_protocol import (  # noqa: E402
    FLAG_ANOMALY_ALERT,
    FLAG_BURST_MODE,
    FLAG_RB_HIGH_WATER,
    FRAME_SIZE,
    BinaryStreamParser,
    TelemetrySample,
    crc16_ccitt_false,
    decode_binary_frame,
    decode_csv_line,
    encode_binary_frame,
    encode_csv_line,
)


class TelemetryProtocolTests(unittest.TestCase):
    def test_crc16_standard_vector(self) -> None:
        self.assertEqual(crc16_ccitt_false(b"123456789"), 0x29B1)

    def test_binary_frame_roundtrip(self) -> None:
        sample = TelemetrySample(
            timestamp_ms=123456,
            seq=42,
            accel_x_mg=-1250,
            accel_y_mg=340,
            accel_z_mg=1012,
            temp_centi_c=2975,
            flags=FLAG_ANOMALY_ALERT | FLAG_BURST_MODE,
        )
        raw = encode_binary_frame(sample)
        self.assertEqual(len(raw), FRAME_SIZE)
        decoded = decode_binary_frame(raw)
        self.assertEqual(decoded, sample)

    def test_binary_frame_rejects_corrupted_crc(self) -> None:
        sample = TelemetrySample(100, 1, 0, 0, 1000, 2500, 0)
        corrupted = bytearray(encode_binary_frame(sample))
        corrupted[8] ^= 0x10
        self.assertIsNone(decode_binary_frame(bytes(corrupted)))

    def test_csv_roundtrip_and_checksum(self) -> None:
        sample = TelemetrySample(500, 7, 10, -20, 1000, 2512, 0)
        encoded = encode_csv_line(sample).decode("ascii")
        self.assertTrue(encoded.startswith("$TLM,500,7,10,-20,1000,2512,0*"))
        self.assertEqual(decode_csv_line(encoded), sample)
        self.assertIsNone(decode_csv_line(encoded.replace("2512", "9999")))

    def test_streaming_parser_handles_fragmentation_noise_and_drops(self) -> None:
        s0 = TelemetrySample(0, 10, 0, 0, 1000, 2500, 0)
        s1 = TelemetrySample(10, 11, 5, -5, 995, 2505, 0)
        s3 = TelemetrySample(30, 13, 10, 0, 1005, 2510, 0)  # seq 12 dropped

        false_sync = bytearray(encode_binary_frame(s1))
        false_sync[6] ^= 0xFF  # bad CRC

        stream = b"\x00\xFF\xAA" + encode_binary_frame(s0) + bytes(false_sync) + encode_binary_frame(s1) + encode_binary_frame(s3)
        parser = BinaryStreamParser()
        decoded = []
        # Feed 3 bytes at a time to simulate arbitrary UART DMA / USB-CDC fragmentation
        for i in range(0, len(stream), 3):
            decoded.extend(parser.feed(stream[i : i + 3]))

        self.assertEqual(decoded, [s0, s1, s3])
        self.assertEqual(parser.stats.frames_ok, 3)
        self.assertEqual(parser.stats.crc_errors, 1)
        self.assertEqual(parser.stats.dropped_packets, 1)
        self.assertGreaterEqual(parser.stats.resync_bytes, 3)


class AnomalyAndSimulatorTests(unittest.TestCase):
    def test_anomaly_detector_flags_thresholds_and_hw_flags(self) -> None:
        detector = AnomalyDetector(
            AnomalyThresholds(accel_mag_max_g=2.5, accel_axis_max_g=2.2, temp_min_c=0.0, temp_max_c=45.0)
        )
        normal = TelemetrySample(10, 1, 50, -30, 1000, 2650, 0)
        self.assertIsNone(detector.evaluate(normal))

        shock = TelemetrySample(20, 2, 2600, 0, 1000, 2650, 0)
        ev = detector.evaluate(shock)
        self.assertIsNotNone(ev)
        assert ev is not None
        self.assertTrue(any(r.startswith("ACCEL_MAG") for r in ev.reasons))
        self.assertTrue(any(r.startswith("ACCEL_AXIS") for r in ev.reasons))

        hot = TelemetrySample(30, 3, 0, 0, 1000, 4800, FLAG_RB_HIGH_WATER)
        ev2 = detector.evaluate(hot)
        self.assertIsNotNone(ev2)
        assert ev2 is not None
        self.assertTrue(any(r.startswith("TEMP_HIGH") for r in ev2.reasons))
        self.assertIn("UART_RB_HIGH_WATER", ev2.reasons)

    def test_simulator_end_to_end_session(self) -> None:
        sim = TelemetrySimulator(sample_rate_hz=100.0, seed=123, inject_anomalies=True, noise_probability=0.05)
        session = TelemetrySession(window_size=500)
        try:
            for chunk in sim.stream_bytes(800):  # 8 seconds @ 100 Hz
                session.process_bytes(chunk)
        finally:
            session.close()

        self.assertEqual(session.parser.stats.frames_ok, 800)
        self.assertEqual(session.parser.stats.crc_errors, 0)
        self.assertGreater(session.detector.total_anomalies, 0)


if __name__ == "__main__":
    unittest.main()

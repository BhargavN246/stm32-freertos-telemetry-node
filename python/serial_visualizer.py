"""Real-time serial telemetry parser, anomaly flagger, and waveform visualizer.

Examples:
    # Live STM32 board over USB-UART with Matplotlib waveform plot
    python python/serial_visualizer.py --port COM3 --baud 115200

    # Hardware-free 100 Hz simulation with live plot
    python python/serial_visualizer.py --simulate

    # Headless terminal monitor + CSV export (no GUI dependencies required)
    python python/serial_visualizer.py --simulate --no-gui --duration 5 --csv-out logs/sim.csv
"""

from __future__ import annotations

import argparse
from collections import deque
import csv
from pathlib import Path
import sys
import time
from typing import Deque, Optional, TextIO

from anomaly_detector import AnomalyDetector, AnomalyThresholds
from simulator import TelemetrySimulator
from telemetry_protocol import BinaryStreamParser, TelemetrySample


class TelemetrySession:
    """Manages stream decoding, anomaly detection, rolling buffers, and CSV logging."""

    def __init__(
        self,
        window_size: int = 300,
        thresholds: Optional[AnomalyThresholds] = None,
        csv_path: Optional[str] = None,
    ) -> None:
        self.parser = BinaryStreamParser()
        self.detector = AnomalyDetector(thresholds)
        self.times_s: Deque[float] = deque(maxlen=window_size)
        self.ax_g: Deque[float] = deque(maxlen=window_size)
        self.ay_g: Deque[float] = deque(maxlen=window_size)
        self.az_g: Deque[float] = deque(maxlen=window_size)
        self.amag_g: Deque[float] = deque(maxlen=window_size)
        self.temp_c: Deque[float] = deque(maxlen=window_size)
        self.anomaly_t: Deque[float] = deque(maxlen=window_size)
        self.anomaly_mag: Deque[float] = deque(maxlen=window_size)
        self._t0_ms: Optional[int] = None
        self._csv_file: Optional[TextIO] = None
        self._csv_writer: Optional[csv.writer] = None

        if csv_path:
            out_path = Path(csv_path)
            out_path.parent.mkdir(parents=True, exist_ok=True)
            self._csv_file = out_path.open("w", newline="", encoding="utf-8")
            self._csv_writer = csv.writer(self._csv_file)
            self._csv_writer.writerow(
                [
                    "timestamp_ms",
                    "seq",
                    "accel_x_g",
                    "accel_y_g",
                    "accel_z_g",
                    "accel_mag_g",
                    "temp_c",
                    "flags",
                    "anomaly_reasons",
                ]
            )

    def close(self) -> None:
        if self._csv_file is not None:
            self._csv_file.close()
            self._csv_file = None

    def process_bytes(self, data: bytes) -> list[tuple[TelemetrySample, list[str]]]:
        results: list[tuple[TelemetrySample, list[str]]] = []
        for sample in self.parser.feed(data):
            if self._t0_ms is None:
                self._t0_ms = sample.timestamp_ms
            t_rel = (sample.timestamp_ms - self._t0_ms) / 1000.0
            event = self.detector.evaluate(sample)
            reasons = event.reasons if event else []

            self.times_s.append(t_rel)
            self.ax_g.append(sample.accel_x_g)
            self.ay_g.append(sample.accel_y_g)
            self.az_g.append(sample.accel_z_g)
            self.amag_g.append(sample.accel_mag_g)
            self.temp_c.append(sample.temp_c)
            if event is not None:
                self.anomaly_t.append(t_rel)
                self.anomaly_mag.append(sample.accel_mag_g)

            if self._csv_writer is not None:
                self._csv_writer.writerow(
                    [
                        sample.timestamp_ms,
                        sample.seq,
                        f"{sample.accel_x_g:.3f}",
                        f"{sample.accel_y_g:.3f}",
                        f"{sample.accel_z_g:.3f}",
                        f"{sample.accel_mag_g:.3f}",
                        f"{sample.temp_c:.2f}",
                        f"0x{sample.flags:02X}",
                        ";".join(reasons),
                    ]
                )
            results.append((sample, reasons))
        return results


def _open_serial(port: str, baud: int):
    try:
        import serial  # type: ignore[import-not-found]
    except ImportError as exc:
        raise RuntimeError(
            "pyserial is required for live serial capture. Install with: pip install -r python/requirements.txt"
        ) from exc
    return serial.Serial(port=port, baudrate=baud, timeout=0.05)


def run_headless(args: argparse.Namespace, session: TelemetrySession) -> int:
    """Stream telemetry in terminal mode without requiring Matplotlib."""
    start = time.monotonic()
    last_print = start
    sim = (
        TelemetrySimulator(
            sample_rate_hz=args.rate,
            inject_anomalies=True,
            noise_probability=0.03,
            drop_probability=0.005,
        )
        if args.simulate
        else None
    )
    ser = None if args.simulate else _open_serial(args.port, args.baud)
    sim_iter = sim.stream_bytes(10_000_000) if sim is not None else None

    print(
        f"Streaming telemetry ({'SIMULATION' if args.simulate else f'{args.port} @ {args.baud} baud'}) "
        f"| thresholds: |a|>{args.accel_limit:.2f}g, T not in [{args.temp_min:.1f}, {args.temp_max:.1f}]C"
    )

    try:
        while True:
            now = time.monotonic()
            if args.duration > 0 and (now - start) >= args.duration:
                break

            if sim_iter is not None:
                chunk = next(sim_iter)
                time.sleep(1.0 / args.rate)
            else:
                assert ser is not None
                chunk = ser.read(256)

            for sample, reasons in session.process_bytes(chunk):
                if reasons:
                    print(
                        f"[ALERT] t={sample.timestamp_ms:7d}ms seq={sample.seq:5d} "
                        f"|a|={sample.accel_mag_g:.2f}g T={sample.temp_c:.2f}C -> {', '.join(reasons)}"
                    )
                elif (now - last_print) >= 0.5:
                    print(
                        f"[DATA ] t={sample.timestamp_ms:7d}ms seq={sample.seq:5d} "
                        f"a=({sample.accel_x_g:+.2f},{sample.accel_y_g:+.2f},{sample.accel_z_g:+.2f})g "
                        f"T={sample.temp_c:.2f}C ok={session.parser.stats.frames_ok} "
                        f"drops={session.parser.stats.dropped_packets} crc_err={session.parser.stats.crc_errors}"
                    )
                    last_print = now
    except KeyboardInterrupt:
        print("\nStopped by user.")
    finally:
        if ser is not None:
            ser.close()

    st = session.parser.stats
    print(
        f"Summary: frames_ok={st.frames_ok}, dropped={st.dropped_packets}, "
        f"crc_errors={st.crc_errors}, resync_bytes={st.resync_bytes}, "
        f"anomalies={session.detector.total_anomalies}"
    )
    return 0


def run_gui(args: argparse.Namespace, session: TelemetrySession) -> int:
    """Real-time Matplotlib dashboard plotting accel X/Y/Z, magnitude, temperature, and anomalies."""
    try:
        import matplotlib.pyplot as plt  # type: ignore[import-not-found]
        from matplotlib.animation import FuncAnimation  # type: ignore[import-not-found]
    except ImportError as exc:
        raise RuntimeError(
            "matplotlib is required for GUI plotting. Install with: "
            "pip install -r python/requirements.txt (or pass --no-gui)."
        ) from exc

    sim = (
        TelemetrySimulator(
            sample_rate_hz=args.rate,
            inject_anomalies=True,
            noise_probability=0.02,
            drop_probability=0.002,
        )
        if args.simulate
        else None
    )
    ser = None if args.simulate else _open_serial(args.port, args.baud)
    sim_iter = sim.stream_bytes(10_000_000) if sim is not None else None

    fig, (ax_acc, ax_tmp) = plt.subplots(2, 1, figsize=(11, 7), sharex=True)
    fig.canvas.manager.set_window_title("STM32 FreeRTOS Multi-Sensor Telemetry Monitor")

    line_x, = ax_acc.plot([], [], label="Accel X (g)", linewidth=1.0, alpha=0.8)
    line_y, = ax_acc.plot([], [], label="Accel Y (g)", linewidth=1.0, alpha=0.8)
    line_z, = ax_acc.plot([], [], label="Accel Z (g)", linewidth=1.0, alpha=0.8)
    line_mag, = ax_acc.plot([], [], label="|a| Mag (g)", linewidth=1.6, color="#1f2937")
    anom_pts = ax_acc.scatter([], [], color="#dc2626", s=26, zorder=5, label="Anomaly")
    ax_acc.axhline(args.accel_limit, color="#dc2626", linestyle="--", linewidth=0.9, label="Max |a|")
    ax_acc.set_ylabel("Acceleration (g)")
    ax_acc.set_ylim(-3.0, 4.2)
    ax_acc.grid(True, alpha=0.3)
    ax_acc.legend(loc="upper left", ncol=3, fontsize=8)

    line_temp, = ax_tmp.plot([], [], color="#ea580c", linewidth=1.5, label="TMP117 Temp (°C)")
    ax_tmp.axhline(args.temp_max, color="#dc2626", linestyle="--", linewidth=0.9, label="Max Temp")
    ax_tmp.axhline(args.temp_min, color="#2563eb", linestyle="--", linewidth=0.9, label="Min Temp")
    ax_tmp.set_xlabel("Elapsed Time (s)")
    ax_tmp.set_ylabel("Temperature (°C)")
    ax_tmp.set_ylim(args.temp_min - 5.0, args.temp_max + 10.0)
    ax_tmp.grid(True, alpha=0.3)
    ax_tmp.legend(loc="upper left", ncol=3, fontsize=8)

    status_text = fig.text(0.02, 0.96, "", fontsize=9, family="monospace")

    def update(_frame: int):
        if sim_iter is not None:
            # 3 frames per 30 ms animation tick ~ 100 Hz effective display cadence
            raw = b"".join(next(sim_iter) for _ in range(3))
        else:
            assert ser is not None
            raw = ser.read(512)
        session.process_bytes(raw)

        if not session.times_s:
            return line_x, line_y, line_z, line_mag, line_temp

        t = list(session.times_s)
        line_x.set_data(t, list(session.ax_g))
        line_y.set_data(t, list(session.ay_g))
        line_z.set_data(t, list(session.az_g))
        line_mag.set_data(t, list(session.amag_g))
        line_temp.set_data(t, list(session.temp_c))

        if session.anomaly_t:
            t_min = t[0]
            pts = [
                (at, am) for at, am in zip(session.anomaly_t, session.anomaly_mag) if at >= t_min
            ]
            anom_pts.set_offsets(pts if pts else [(float("nan"), float("nan"))])
        ax_acc.set_xlim(t[0], max(t[-1], t[0] + 1.0))

        st = session.parser.stats
        status_text.set_text(
            f"frames={st.frames_ok}  drops={st.dropped_packets}  crc_err={st.crc_errors}  "
            f"resync={st.resync_bytes}  anomalies={session.detector.total_anomalies}"
        )
        return line_x, line_y, line_z, line_mag, line_temp, status_text

    _anim = FuncAnimation(fig, update, interval=30, blit=False, cache_frame_data=False)
    plt.tight_layout(rect=(0, 0, 1, 0.94))
    try:
        plt.show()
    finally:
        if ser is not None:
            ser.close()
    return 0


def parse_args(argv: Optional[list[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Real-time STM32 multi-sensor telemetry visualizer")
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--port", help="Serial port (e.g., COM3 or /dev/ttyACM0)")
    source.add_argument("--simulate", action="store_true", help="Use built-in 100 Hz software simulator")

    parser.add_argument("--baud", type=int, default=115200, help="UART baud rate (default: 115200)")
    parser.add_argument("--rate", type=float, default=100.0, help="Simulator rate in Hz (default: 100)")
    parser.add_argument("--window", type=int, default=400, help="Rolling plot window in samples")
    parser.add_argument("--accel-limit", type=float, default=2.5, help="Max accel magnitude anomaly limit (g)")
    parser.add_argument("--axis-limit", type=float, default=2.2, help="Max per-axis accel anomaly limit (g)")
    parser.add_argument("--temp-min", type=float, default=0.0, help="Min temperature limit (C)")
    parser.add_argument("--temp-max", type=float, default=45.0, help="Max temperature limit (C)")
    parser.add_argument("--csv-out", help="Optional path to save decoded telemetry CSV")
    parser.add_argument("--no-gui", action="store_true", help="Run in headless terminal mode")
    parser.add_argument("--duration", type=float, default=0.0, help="Auto-stop after N seconds (headless mode)")
    return parser.parse_args(argv)


def main(argv: Optional[list[str]] = None) -> int:
    args = parse_args(argv)
    thresholds = AnomalyThresholds(
        accel_mag_max_g=args.accel_limit,
        accel_axis_max_g=args.axis_limit,
        temp_min_c=args.temp_min,
        temp_max_c=args.temp_max,
    )
    session = TelemetrySession(
        window_size=args.window,
        thresholds=thresholds,
        csv_path=args.csv_out,
    )
    try:
        if args.no_gui:
            return run_headless(args, session)
        return run_gui(args, session)
    except RuntimeError as err:
        print(f"Error: {err}", file=sys.stderr)
        return 1
    finally:
        session.close()


if __name__ == "__main__":
    raise SystemExit(main())

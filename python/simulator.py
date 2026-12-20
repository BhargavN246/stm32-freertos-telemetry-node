"""Software telemetry generator simulating 100 Hz ADXL345 + TMP117 node output."""

from __future__ import annotations

import math
import random
from typing import Iterator

from telemetry_protocol import (
    FLAG_ANOMALY_ALERT,
    FLAG_BURST_MODE,
    TelemetrySample,
    encode_binary_frame,
)


class TelemetrySimulator:
    """Generates realistic 100 Hz binary telemetry streams with anomalies and noise."""

    def __init__(
        self,
        sample_rate_hz: float = 100.0,
        seed: int = 42,
        inject_anomalies: bool = True,
        noise_probability: float = 0.0,
        drop_probability: float = 0.0,
    ) -> None:
        self.sample_rate_hz = sample_rate_hz
        self.dt_ms = int(round(1000.0 / sample_rate_hz))
        self.rng = random.Random(seed)
        self.inject_anomalies = inject_anomalies
        self.noise_probability = noise_probability
        self.drop_probability = drop_probability
        self._seq = 0
        self._tick = 0

    def next_sample(self) -> TelemetrySample:
        t_s = self._tick / self.sample_rate_hz
        ts_ms = self._tick * self.dt_ms

        # Nominal motion: gentle multi-axis oscillation + gravity along Z (~1000 mg)
        ax = 120.0 * math.sin(2.0 * math.pi * 0.8 * t_s) + self.rng.gauss(0.0, 12.0)
        ay = 90.0 * math.cos(2.0 * math.pi * 0.6 * t_s) + self.rng.gauss(0.0, 12.0)
        az = 1000.0 + 45.0 * math.sin(2.0 * math.pi * 1.4 * t_s) + self.rng.gauss(0.0, 14.0)
        temp_c = 28.5 + 1.8 * math.sin(2.0 * math.pi * 0.04 * t_s) + self.rng.gauss(0.0, 0.08)

        flags = 0

        if self.inject_anomalies:
            # Vibration shock burst every ~4 seconds
            phase = self._tick % int(self.sample_rate_hz * 4)
            if 180 <= phase < 192:
                ax += self.rng.uniform(1900.0, 2600.0)
                ay += self.rng.uniform(-900.0, 900.0)
                az += self.rng.uniform(800.0, 1400.0)
                flags |= FLAG_BURST_MODE | FLAG_ANOMALY_ALERT

            # Thermal excursion window every ~10 seconds
            thermal_phase = self._tick % int(self.sample_rate_hz * 10)
            if 650 <= thermal_phase < 720:
                temp_c += 20.5  # ~49 C -> triggers > 45 C alert
                flags |= FLAG_ANOMALY_ALERT

        sample = TelemetrySample(
            timestamp_ms=ts_ms,
            seq=self._seq & 0xFFFF,
            accel_x_mg=int(round(ax)),
            accel_y_mg=int(round(ay)),
            accel_z_mg=int(round(az)),
            temp_centi_c=int(round(temp_c * 100.0)),
            flags=flags,
        )
        self._seq += 1
        self._tick += 1
        return sample

    def stream_bytes(self, count: int) -> Iterator[bytes]:
        """Yield encoded binary frames with optional drops and stray noise bytes."""
        for _ in range(count):
            sample = self.next_sample()
            if self.drop_probability > 0.0 and self.rng.random() < self.drop_probability:
                continue
            raw = encode_binary_frame(sample)
            if self.noise_probability > 0.0 and self.rng.random() < self.noise_probability:
                raw = bytes(self.rng.randint(0, 255) for _ in range(self.rng.randint(1, 5))) + raw
            yield raw

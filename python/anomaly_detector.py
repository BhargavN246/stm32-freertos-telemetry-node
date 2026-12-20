"""Threshold and flag-based anomaly detection for real-time telemetry."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import List

from telemetry_protocol import (
    FLAG_ACCEL_FAULT,
    FLAG_RB_HIGH_WATER,
    FLAG_TEMP_FAULT,
    TelemetrySample,
)


@dataclass
class AnomalyThresholds:
    """Engineering-unit thresholds aligned with firmware/app/app_config.h."""

    accel_mag_max_g: float = 2.5
    accel_axis_max_g: float = 2.2
    temp_min_c: float = 0.0
    temp_max_c: float = 45.0


@dataclass
class AnomalyEvent:
    timestamp_ms: int
    seq: int
    reasons: List[str] = field(default_factory=list)
    accel_mag_g: float = 0.0
    temp_c: float = 0.0


class AnomalyDetector:
    """Evaluates decoded telemetry samples and records anomaly events."""

    def __init__(self, thresholds: AnomalyThresholds | None = None) -> None:
        self.thresholds = thresholds or AnomalyThresholds()
        self.total_samples = 0
        self.total_anomalies = 0
        self.events: List[AnomalyEvent] = []

    def evaluate(self, sample: TelemetrySample) -> AnomalyEvent | None:
        self.total_samples += 1
        reasons: List[str] = []
        mag = sample.accel_mag_g

        if mag > self.thresholds.accel_mag_max_g:
            reasons.append(f"ACCEL_MAG({mag:.2f}g>{self.thresholds.accel_mag_max_g:.2f}g)")

        axis_lim = self.thresholds.accel_axis_max_g
        if (
            abs(sample.accel_x_g) > axis_lim
            or abs(sample.accel_y_g) > axis_lim
            or abs(sample.accel_z_g) > axis_lim
        ):
            reasons.append(
                f"ACCEL_AXIS({sample.accel_x_g:.2f},{sample.accel_y_g:.2f},{sample.accel_z_g:.2f}g)"
            )

        if sample.temp_c > self.thresholds.temp_max_c:
            reasons.append(f"TEMP_HIGH({sample.temp_c:.2f}C>{self.thresholds.temp_max_c:.2f}C)")
        elif sample.temp_c < self.thresholds.temp_min_c:
            reasons.append(f"TEMP_LOW({sample.temp_c:.2f}C<{self.thresholds.temp_min_c:.2f}C)")

        if sample.flags & FLAG_ACCEL_FAULT:
            reasons.append("SENSOR_FAULT_ACCEL")
        if sample.flags & FLAG_TEMP_FAULT:
            reasons.append("SENSOR_FAULT_TEMP")
        if sample.flags & FLAG_RB_HIGH_WATER:
            reasons.append("UART_RB_HIGH_WATER")

        if not reasons:
            return None

        event = AnomalyEvent(
            timestamp_ms=sample.timestamp_ms,
            seq=sample.seq,
            reasons=reasons,
            accel_mag_g=mag,
            temp_c=sample.temp_c,
        )
        self.total_anomalies += 1
        self.events.append(event)
        if len(self.events) > 200:
            del self.events[:-200]
        return event

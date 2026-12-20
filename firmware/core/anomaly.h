#ifndef ANOMALY_H
#define ANOMALY_H

#include "telemetry_protocol.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t accel_mag_max_mg;   /* e.g. 2500 mg (2.5 g) */
    int16_t accel_axis_max_mg;  /* e.g. 2200 mg (2.2 g) */
    int16_t temp_min_centi_c;   /* e.g. 0 (0.00 C) */
    int16_t temp_max_centi_c;   /* e.g. 4500 (45.00 C) */
} anomaly_config_t;

#define ANOMALY_NONE        0U
#define ANOMALY_ACCEL_MAG   (1U << 0)
#define ANOMALY_ACCEL_AXIS  (1U << 1)
#define ANOMALY_TEMP_HIGH   (1U << 2)
#define ANOMALY_TEMP_LOW    (1U << 3)

void anomaly_default_config(anomaly_config_t *cfg);
uint8_t anomaly_evaluate(const anomaly_config_t *cfg, const telemetry_sample_t *sample);
uint64_t anomaly_accel_mag_sq(int16_t ax_mg, int16_t ay_mg, int16_t az_mg);

#ifdef __cplusplus
}
#endif

#endif /* ANOMALY_H */

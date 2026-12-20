#include "anomaly.h"

#include <stddef.h>

static int32_t abs_i32(int32_t v) {
    return (v < 0) ? -v : v;
}

void anomaly_default_config(anomaly_config_t *cfg) {
    if (cfg == NULL) {
        return;
    }
    cfg->accel_mag_max_mg = 2500;
    cfg->accel_axis_max_mg = 2200;
    cfg->temp_min_centi_c = 0;
    cfg->temp_max_centi_c = 4500;
}

uint64_t anomaly_accel_mag_sq(int16_t ax_mg, int16_t ay_mg, int16_t az_mg) {
    int64_t x = (int64_t)ax_mg;
    int64_t y = (int64_t)ay_mg;
    int64_t z = (int64_t)az_mg;
    return (uint64_t)(x * x + y * y + z * z);
}

uint8_t anomaly_evaluate(const anomaly_config_t *cfg, const telemetry_sample_t *sample) {
    if ((cfg == NULL) || (sample == NULL)) {
        return ANOMALY_NONE;
    }

    uint8_t reasons = ANOMALY_NONE;

    uint64_t mag_sq = anomaly_accel_mag_sq(
        sample->accel_x_mg, sample->accel_y_mg, sample->accel_z_mg
    );
    uint64_t limit_sq = (uint64_t)cfg->accel_mag_max_mg * (uint64_t)cfg->accel_mag_max_mg;
    if (mag_sq > limit_sq) {
        reasons |= ANOMALY_ACCEL_MAG;
    }

    int32_t axis_lim = (int32_t)cfg->accel_axis_max_mg;
    if ((abs_i32(sample->accel_x_mg) > axis_lim) ||
        (abs_i32(sample->accel_y_mg) > axis_lim) ||
        (abs_i32(sample->accel_z_mg) > axis_lim)) {
        reasons |= ANOMALY_ACCEL_AXIS;
    }

    if (sample->temp_centi_c > cfg->temp_max_centi_c) {
        reasons |= ANOMALY_TEMP_HIGH;
    } else if (sample->temp_centi_c < cfg->temp_min_centi_c) {
        reasons |= ANOMALY_TEMP_LOW;
    }

    return reasons;
}

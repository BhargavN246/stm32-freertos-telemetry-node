#include "anomaly.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    anomaly_config_t cfg;
    anomaly_default_config(&cfg);

    telemetry_sample_t normal = {
        .timestamp_ms = 100U,
        .seq = 1U,
        .accel_x_mg = 50,
        .accel_y_mg = -30,
        .accel_z_mg = 1000,
        .temp_centi_c = 2650,
        .flags = 0U
    };
    assert(anomaly_evaluate(&cfg, &normal) == ANOMALY_NONE);

    telemetry_sample_t shock = normal;
    shock.accel_x_mg = 2600;
    uint8_t reasons = anomaly_evaluate(&cfg, &shock);
    assert((reasons & ANOMALY_ACCEL_MAG) != 0U);
    assert((reasons & ANOMALY_ACCEL_AXIS) != 0U);

    telemetry_sample_t hot = normal;
    hot.temp_centi_c = 4800;
    assert(anomaly_evaluate(&cfg, &hot) == ANOMALY_TEMP_HIGH);

    telemetry_sample_t cold = normal;
    cold.temp_centi_c = -150;
    assert(anomaly_evaluate(&cfg, &cold) == ANOMALY_TEMP_LOW);

    /* Ensure extreme int16 values do not overflow mag_sq */
    telemetry_sample_t extreme = normal;
    extreme.accel_x_mg = -32768;
    extreme.accel_y_mg = 32767;
    extreme.accel_z_mg = -32768;
    assert((anomaly_evaluate(&cfg, &extreme) & ANOMALY_ACCEL_MAG) != 0U);

    printf("PASS: test_anomaly\n");
    return 0;
}

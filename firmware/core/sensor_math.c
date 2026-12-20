#include "sensor_math.h"

static int16_t clamp_i16(int32_t value) {
    if (value > 32767) {
        return 32767;
    }
    if (value < -32768) {
        return -32768;
    }
    return (int16_t)value;
}

int16_t adxl345_raw_to_mg(int16_t raw_counts) {
    /* 3.9 mg/LSB = 39 / 10 mg/LSB with half-up rounding preserving sign */
    int32_t scaled = (int32_t)raw_counts * 39;
    int32_t rounded = (scaled >= 0) ? ((scaled + 5) / 10) : ((scaled - 5) / 10);
    return clamp_i16(rounded);
}

int16_t tmp117_raw_to_centi_c(int16_t raw_counts) {
    /* 1 LSB = 1/128 C = 100/128 centi-C = 25/32 centi-C */
    int32_t scaled = (int32_t)raw_counts * 25;
    int32_t rounded = (scaled >= 0) ? ((scaled + 16) / 32) : ((scaled - 16) / 32);
    return clamp_i16(rounded);
}

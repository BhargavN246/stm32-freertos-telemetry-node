#ifndef SENSOR_MATH_H
#define SENSOR_MATH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Converts a raw ADXL345 16-bit signed axis reading (full-resolution mode,
 * 3.9 mg/LSB per Analog Devices datasheet) into milli-g (mg) with rounding.
 */
int16_t adxl345_raw_to_mg(int16_t raw_counts);

/**
 * Converts a raw TMP117 16-bit two's complement temperature register reading
 * (7.8125 mC/LSB = 1/128 C/LSB per TI datasheet) into centi-degrees C (0.01 C).
 */
int16_t tmp117_raw_to_centi_c(int16_t raw_counts);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_MATH_H */

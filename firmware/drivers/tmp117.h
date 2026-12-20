#ifndef TMP117_H
#define TMP117_H

#include <stdbool.h>
#include <stdint.h>

#ifdef STM32F401xE
#include "stm32f4xx_hal.h"
#elif defined(STM32F411xE)
#include "stm32f4xx_hal.h"
#else
#include "stm32_hal_stub.h"
#endif

/* TMP117 7-bit I2C address (ADD0 -> GND = 0x48) shifted for STM32 HAL */
#define TMP117_I2C_ADDR_DEFAULT  (0x48U << 1)

/* TMP117 register map */
#define TMP117_REG_TEMP_RESULT   0x00U
#define TMP117_REG_CONFIG        0x01U
#define TMP117_REG_DEVICE_ID     0x0FU

#define TMP117_DEVICE_ID_VALUE   0x0117U

/* Continuous conversion, 15.5 ms cycle (~64.5 Hz native update), no averaging */
#define TMP117_CFG_CONTINUOUS_FAST  0x0000U

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint16_t addr_8bit;
    uint32_t timeout_ms;
    uint32_t bus_errors;
} tmp117_t;

bool tmp117_init(tmp117_t *dev, I2C_HandleTypeDef *hi2c, uint16_t addr_8bit);
bool tmp117_read_centi_c(tmp117_t *dev, int16_t *temp_centi_c_out);

#endif /* TMP117_H */

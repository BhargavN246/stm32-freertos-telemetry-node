#ifndef ADXL345_H
#define ADXL345_H

#include <stdbool.h>
#include <stdint.h>

#ifdef STM32F401xE
#include "stm32f4xx_hal.h"
#elif defined(STM32F411xE)
#include "stm32f4xx_hal.h"
#else
#include "stm32_hal_stub.h"
#endif

/* ADXL345 SPI register map */
#define ADXL345_REG_DEVID        0x00U
#define ADXL345_REG_BW_RATE      0x2CU
#define ADXL345_REG_POWER_CTL    0x2DU
#define ADXL345_REG_DATA_FORMAT  0x31U
#define ADXL345_REG_DATAX0       0x32U

#define ADXL345_DEVID_EXPECTED   0xE5U
#define ADXL345_SPI_READ         0x80U
#define ADXL345_SPI_MULTIBYTE    0x40U

/* Configuration flags */
#define ADXL345_RATE_100HZ       0x0AU  /* Normal power, 100 Hz ODR */
#define ADXL345_POWER_MEASURE    0x08U
#define ADXL345_FORMAT_FULL_4G   0x09U  /* FULL_RES=1 (3.9 mg/LSB), +/-4g range */

typedef struct {
    SPI_HandleTypeDef *hspi;
    GPIO_TypeDef *cs_port;
    uint16_t cs_pin;
    uint32_t timeout_ms;
    uint32_t bus_errors;
} adxl345_t;

typedef struct {
    int16_t x_mg;
    int16_t y_mg;
    int16_t z_mg;
} adxl345_sample_t;

bool adxl345_init(adxl345_t *dev,
                  SPI_HandleTypeDef *hspi,
                  GPIO_TypeDef *cs_port,
                  uint16_t cs_pin);

bool adxl345_read_sample(adxl345_t *dev, adxl345_sample_t *out);

#endif /* ADXL345_H */

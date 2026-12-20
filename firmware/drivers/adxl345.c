#include "adxl345.h"
#include "sensor_math.h"

static inline void cs_low(const adxl345_t *dev) {
    HAL_GPIO_WritePin(dev->cs_port, dev->cs_pin, GPIO_PIN_RESET);
}

static inline void cs_high(const adxl345_t *dev) {
    HAL_GPIO_WritePin(dev->cs_port, dev->cs_pin, GPIO_PIN_SET);
}

static bool adxl345_write_reg(adxl345_t *dev, uint8_t reg, uint8_t val) {
    uint8_t tx[2] = { (uint8_t)(reg & 0x3FU), val };
    cs_low(dev);
    HAL_StatusTypeDef st = HAL_SPI_Transmit(dev->hspi, tx, sizeof(tx), dev->timeout_ms);
    cs_high(dev);
    if (st != HAL_OK) {
        dev->bus_errors++;
        return false;
    }
    return true;
}

static bool adxl345_read_regs(adxl345_t *dev, uint8_t reg, uint8_t *buf, uint16_t len) {
    uint8_t cmd = (uint8_t)(reg | ADXL345_SPI_READ);
    if (len > 1U) {
        cmd |= ADXL345_SPI_MULTIBYTE;
    }

    cs_low(dev);
    HAL_StatusTypeDef st = HAL_SPI_Transmit(dev->hspi, &cmd, 1U, dev->timeout_ms);
    if (st == HAL_OK) {
        st = HAL_SPI_Receive(dev->hspi, buf, len, dev->timeout_ms);
    }
    cs_high(dev);

    if (st != HAL_OK) {
        dev->bus_errors++;
        return false;
    }
    return true;
}

bool adxl345_init(adxl345_t *dev,
                  SPI_HandleTypeDef *hspi,
                  GPIO_TypeDef *cs_port,
                  uint16_t cs_pin) {
    if ((dev == NULL) || (hspi == NULL) || (cs_port == NULL)) {
        return false;
    }

    dev->hspi = hspi;
    dev->cs_port = cs_port;
    dev->cs_pin = cs_pin;
    dev->timeout_ms = 5U;
    dev->bus_errors = 0U;

    cs_high(dev);

    uint8_t dev_id = 0U;
    if (!adxl345_read_regs(dev, ADXL345_REG_DEVID, &dev_id, 1U)) {
        return false;
    }
    if (dev_id != ADXL345_DEVID_EXPECTED) {
        return false;
    }

    if (!adxl345_write_reg(dev, ADXL345_REG_BW_RATE, ADXL345_RATE_100HZ)) {
        return false;
    }
    if (!adxl345_write_reg(dev, ADXL345_REG_DATA_FORMAT, ADXL345_FORMAT_FULL_4G)) {
        return false;
    }
    return adxl345_write_reg(dev, ADXL345_REG_POWER_CTL, ADXL345_POWER_MEASURE);
}

bool adxl345_read_sample(adxl345_t *dev, adxl345_sample_t *out) {
    if ((dev == NULL) || (out == NULL)) {
        return false;
    }

    uint8_t raw[6] = { 0 };
    if (!adxl345_read_regs(dev, ADXL345_REG_DATAX0, raw, sizeof(raw))) {
        return false;
    }

    int16_t rx = (int16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8U));
    int16_t ry = (int16_t)((uint16_t)raw[2] | ((uint16_t)raw[3] << 8U));
    int16_t rz = (int16_t)((uint16_t)raw[4] | ((uint16_t)raw[5] << 8U));

    out->x_mg = adxl345_raw_to_mg(rx);
    out->y_mg = adxl345_raw_to_mg(ry);
    out->z_mg = adxl345_raw_to_mg(rz);
    return true;
}

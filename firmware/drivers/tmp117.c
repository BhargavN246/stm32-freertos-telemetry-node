#include "tmp117.h"
#include "sensor_math.h"

static bool tmp117_read_reg16(tmp117_t *dev, uint8_t reg, uint16_t *val_out) {
    uint8_t buf[2] = { 0 };
    HAL_StatusTypeDef st = HAL_I2C_Mem_Read(
        dev->hi2c, dev->addr_8bit, reg, I2C_MEMADD_SIZE_8BIT, buf, sizeof(buf), dev->timeout_ms
    );
    if (st != HAL_OK) {
        dev->bus_errors++;
        return false;
    }
    *val_out = (uint16_t)(((uint16_t)buf[0] << 8U) | (uint16_t)buf[1]);
    return true;
}

static bool tmp117_write_reg16(tmp117_t *dev, uint8_t reg, uint16_t val) {
    uint8_t buf[2] = { (uint8_t)(val >> 8U), (uint8_t)(val & 0xFFU) };
    HAL_StatusTypeDef st = HAL_I2C_Mem_Write(
        dev->hi2c, dev->addr_8bit, reg, I2C_MEMADD_SIZE_8BIT, buf, sizeof(buf), dev->timeout_ms
    );
    if (st != HAL_OK) {
        dev->bus_errors++;
        return false;
    }
    return true;
}

bool tmp117_init(tmp117_t *dev, I2C_HandleTypeDef *hi2c, uint16_t addr_8bit) {
    if ((dev == NULL) || (hi2c == NULL)) {
        return false;
    }

    dev->hi2c = hi2c;
    dev->addr_8bit = addr_8bit;
    dev->timeout_ms = 5U;
    dev->bus_errors = 0U;

    uint16_t dev_id = 0U;
    if (!tmp117_read_reg16(dev, TMP117_REG_DEVICE_ID, &dev_id)) {
        return false;
    }
    if ((dev_id & 0x0FFFU) != TMP117_DEVICE_ID_VALUE) {
        return false;
    }

    return tmp117_write_reg16(dev, TMP117_REG_CONFIG, TMP117_CFG_CONTINUOUS_FAST);
}

bool tmp117_read_centi_c(tmp117_t *dev, int16_t *temp_centi_c_out) {
    if ((dev == NULL) || (temp_centi_c_out == NULL)) {
        return false;
    }

    uint16_t raw_u16 = 0U;
    if (!tmp117_read_reg16(dev, TMP117_REG_TEMP_RESULT, &raw_u16)) {
        return false;
    }

    *temp_centi_c_out = tmp117_raw_to_centi_c((int16_t)raw_u16);
    return true;
}

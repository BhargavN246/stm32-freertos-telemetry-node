#include "crc16.h"

uint16_t crc16_ccitt_update(uint16_t crc, uint8_t byte) {
    crc ^= (uint16_t)((uint16_t)byte << 8U);
    for (uint8_t bit = 0U; bit < 8U; ++bit) {
        if ((crc & 0x8000U) != 0U) {
            crc = (uint16_t)((crc << 1U) ^ 0x1021U);
        } else {
            crc = (uint16_t)(crc << 1U);
        }
    }
    return crc;
}

uint16_t crc16_ccitt_false(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFU;
    if (data == NULL) {
        return crc;
    }
    for (size_t i = 0U; i < len; ++i) {
        crc = crc16_ccitt_update(crc, data[i]);
    }
    return crc;
}

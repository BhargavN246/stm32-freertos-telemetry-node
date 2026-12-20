#ifndef CRC16_H
#define CRC16_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Computes CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection, no xorout).
 * Standard check vector: "123456789" -> 0x29B1.
 */
uint16_t crc16_ccitt_false(const uint8_t *data, size_t len);

/** Incremental CRC-16/CCITT-FALSE update helper. */
uint16_t crc16_ccitt_update(uint16_t crc, uint8_t byte);

#ifdef __cplusplus
}
#endif

#endif /* CRC16_H */

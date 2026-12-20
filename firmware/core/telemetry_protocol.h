#ifndef TELEMETRY_PROTOCOL_H
#define TELEMETRY_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Binary frame wire format (little-endian):
 *  [0]     0xAA  Sync byte 0
 *  [1]     0x55  Sync byte 1
 *  [2]     msg_type (0x01 = TELEMETRY_MSG_SAMPLE)
 *  [3]     payload_len (15 bytes for sample frame)
 *  [4..18] payload (timestamp_ms, seq, accel_xyz_mg, temp_centi_c, flags)
 *  [19..20] crc16 (CRC-16/CCITT-FALSE over bytes [2..18], little-endian)
 */
#define TELEMETRY_SYNC_0          0xAAU
#define TELEMETRY_SYNC_1          0x55U
#define TELEMETRY_MSG_SAMPLE      0x01U
#define TELEMETRY_SAMPLE_PAYLOAD  15U
#define TELEMETRY_HEADER_SIZE     4U
#define TELEMETRY_CRC_SIZE        2U
#define TELEMETRY_FRAME_SIZE      (TELEMETRY_HEADER_SIZE + TELEMETRY_SAMPLE_PAYLOAD + TELEMETRY_CRC_SIZE)

/* Status / fault bitmask in telemetry_sample_t.flags */
#define TLM_FLAG_ACCEL_FAULT      (1U << 0)
#define TLM_FLAG_TEMP_FAULT       (1U << 1)
#define TLM_FLAG_RB_HIGH_WATER    (1U << 2)
#define TLM_FLAG_ANOMALY_ALERT    (1U << 3)
#define TLM_FLAG_BURST_MODE       (1U << 4)

typedef struct {
    uint32_t timestamp_ms;
    uint16_t seq;
    int16_t accel_x_mg;
    int16_t accel_y_mg;
    int16_t accel_z_mg;
    int16_t temp_centi_c;
    uint8_t flags;
} telemetry_sample_t;

/**
 * Encodes a telemetry sample into a 21-byte framed binary packet with CRC-16.
 * Returns number of bytes written (TELEMETRY_FRAME_SIZE), or 0 on error.
 */
size_t telemetry_encode_frame(const telemetry_sample_t *sample,
                              uint8_t *out_buf,
                              size_t out_capacity);

/**
 * Validates sync bytes, length, and CRC-16, then decodes a binary frame.
 * Returns true if valid.
 */
bool telemetry_decode_frame(const uint8_t *frame,
                            size_t frame_len,
                            telemetry_sample_t *out_sample);

/**
 * Formats a sample as an ASCII CSV sentence with XOR checksum:
 *   $TLM,<ts>,<seq>,<ax_mg>,<ay_mg>,<az_mg>,<temp_cc>,<flags>*<XX>\r\n
 * Returns bytes written (excluding NUL), or 0 on truncation/error.
 */
size_t telemetry_encode_csv(const telemetry_sample_t *sample,
                            char *out_buf,
                            size_t out_capacity);

#ifdef __cplusplus
}
#endif

#endif /* TELEMETRY_PROTOCOL_H */

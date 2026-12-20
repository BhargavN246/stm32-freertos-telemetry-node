#include "telemetry_protocol.h"
#include "crc16.h"

#include <stdio.h>

static void write_u16_le(uint8_t *dst, uint16_t val) {
    dst[0] = (uint8_t)(val & 0xFFU);
    dst[1] = (uint8_t)((val >> 8U) & 0xFFU);
}

static void write_i16_le(uint8_t *dst, int16_t val) {
    write_u16_le(dst, (uint16_t)val);
}

static void write_u32_le(uint8_t *dst, uint32_t val) {
    dst[0] = (uint8_t)(val & 0xFFU);
    dst[1] = (uint8_t)((val >> 8U) & 0xFFU);
    dst[2] = (uint8_t)((val >> 16U) & 0xFFU);
    dst[3] = (uint8_t)((val >> 24U) & 0xFFU);
}

static uint16_t read_u16_le(const uint8_t *src) {
    return (uint16_t)((uint16_t)src[0] | ((uint16_t)src[1] << 8U));
}

static int16_t read_i16_le(const uint8_t *src) {
    return (int16_t)read_u16_le(src);
}

static uint32_t read_u32_le(const uint8_t *src) {
    return (uint32_t)src[0] |
           ((uint32_t)src[1] << 8U) |
           ((uint32_t)src[2] << 16U) |
           ((uint32_t)src[3] << 24U);
}

size_t telemetry_encode_frame(const telemetry_sample_t *sample,
                              uint8_t *out_buf,
                              size_t out_capacity) {
    if ((sample == NULL) || (out_buf == NULL) || (out_capacity < TELEMETRY_FRAME_SIZE)) {
        return 0U;
    }

    out_buf[0] = TELEMETRY_SYNC_0;
    out_buf[1] = TELEMETRY_SYNC_1;
    out_buf[2] = TELEMETRY_MSG_SAMPLE;
    out_buf[3] = TELEMETRY_SAMPLE_PAYLOAD;

    uint8_t *p = &out_buf[TELEMETRY_HEADER_SIZE];
    write_u32_le(&p[0], sample->timestamp_ms);
    write_u16_le(&p[4], sample->seq);
    write_i16_le(&p[6], sample->accel_x_mg);
    write_i16_le(&p[8], sample->accel_y_mg);
    write_i16_le(&p[10], sample->accel_z_mg);
    write_i16_le(&p[12], sample->temp_centi_c);
    p[14] = sample->flags;

    /* CRC covers msg_type, payload_len, and payload bytes [2..18] */
    uint16_t crc = crc16_ccitt_false(&out_buf[2], 2U + TELEMETRY_SAMPLE_PAYLOAD);
    write_u16_le(&out_buf[TELEMETRY_HEADER_SIZE + TELEMETRY_SAMPLE_PAYLOAD], crc);

    return TELEMETRY_FRAME_SIZE;
}

bool telemetry_decode_frame(const uint8_t *frame,
                            size_t frame_len,
                            telemetry_sample_t *out_sample) {
    if ((frame == NULL) || (out_sample == NULL) || (frame_len < TELEMETRY_FRAME_SIZE)) {
        return false;
    }
    if ((frame[0] != TELEMETRY_SYNC_0) ||
        (frame[1] != TELEMETRY_SYNC_1) ||
        (frame[2] != TELEMETRY_MSG_SAMPLE) ||
        (frame[3] != TELEMETRY_SAMPLE_PAYLOAD)) {
        return false;
    }

    uint16_t expected_crc = crc16_ccitt_false(&frame[2], 2U + TELEMETRY_SAMPLE_PAYLOAD);
    uint16_t received_crc = read_u16_le(&frame[TELEMETRY_HEADER_SIZE + TELEMETRY_SAMPLE_PAYLOAD]);
    if (expected_crc != received_crc) {
        return false;
    }

    const uint8_t *p = &frame[TELEMETRY_HEADER_SIZE];
    out_sample->timestamp_ms = read_u32_le(&p[0]);
    out_sample->seq = read_u16_le(&p[4]);
    out_sample->accel_x_mg = read_i16_le(&p[6]);
    out_sample->accel_y_mg = read_i16_le(&p[8]);
    out_sample->accel_z_mg = read_i16_le(&p[10]);
    out_sample->temp_centi_c = read_i16_le(&p[12]);
    out_sample->flags = p[14];
    return true;
}

size_t telemetry_encode_csv(const telemetry_sample_t *sample,
                            char *out_buf,
                            size_t out_capacity) {
    if ((sample == NULL) || (out_buf == NULL) || (out_capacity < 16U)) {
        return 0U;
    }

    char body[96];
    int body_len = snprintf(
        body,
        sizeof(body),
        "TLM,%lu,%u,%d,%d,%d,%d,%u",
        (unsigned long)sample->timestamp_ms,
        (unsigned)sample->seq,
        (int)sample->accel_x_mg,
        (int)sample->accel_y_mg,
        (int)sample->accel_z_mg,
        (int)sample->temp_centi_c,
        (unsigned)sample->flags
    );
    if ((body_len <= 0) || ((size_t)body_len >= sizeof(body))) {
        return 0U;
    }

    uint8_t xor_cs = 0U;
    for (int i = 0; i < body_len; ++i) {
        xor_cs ^= (uint8_t)body[i];
    }

    int written = snprintf(
        out_buf,
        out_capacity,
        "$%s*%02X\r\n",
        body,
        (unsigned)xor_cs
    );
    if ((written <= 0) || ((size_t)written >= out_capacity)) {
        return 0U;
    }
    return (size_t)written;
}

#include "crc16.h"
#include "sensor_math.h"
#include "telemetry_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_crc16_vector(void) {
    const uint8_t vec[] = "123456789";
    assert(crc16_ccitt_false(vec, 9U) == 0x29B1U);
}

static void test_binary_roundtrip(void) {
    telemetry_sample_t in = {
        .timestamp_ms = 123456U,
        .seq = 42U,
        .accel_x_mg = -1250,
        .accel_y_mg = 340,
        .accel_z_mg = 1012,
        .temp_centi_c = 2975,
        .flags = TLM_FLAG_ANOMALY_ALERT | TLM_FLAG_BURST_MODE
    };

    uint8_t frame[TELEMETRY_FRAME_SIZE];
    assert(telemetry_encode_frame(&in, frame, sizeof(frame)) == TELEMETRY_FRAME_SIZE);
    assert(frame[0] == TELEMETRY_SYNC_0 && frame[1] == TELEMETRY_SYNC_1);

    telemetry_sample_t out;
    assert(telemetry_decode_frame(frame, sizeof(frame), &out));
    assert(out.timestamp_ms == in.timestamp_ms);
    assert(out.seq == in.seq);
    assert(out.accel_x_mg == in.accel_x_mg);
    assert(out.accel_y_mg == in.accel_y_mg);
    assert(out.accel_z_mg == in.accel_z_mg);
    assert(out.temp_centi_c == in.temp_centi_c);
    assert(out.flags == in.flags);

    /* Corrupt one payload byte -> decode must reject via CRC */
    frame[7] ^= 0x04U;
    assert(!telemetry_decode_frame(frame, sizeof(frame), &out));
}

static void test_csv_format(void) {
    telemetry_sample_t in = {
        .timestamp_ms = 500U,
        .seq = 7U,
        .accel_x_mg = 10,
        .accel_y_mg = -20,
        .accel_z_mg = 1000,
        .temp_centi_c = 2512,
        .flags = 0U
    };
    char buf[96];
    size_t len = telemetry_encode_csv(&in, buf, sizeof(buf));
    assert(len > 0U);
    assert(strncmp(buf, "$TLM,500,7,10,-20,1000,2512,0*", 30) == 0);
}

static void test_sensor_scaling(void) {
    assert(adxl345_raw_to_mg(256) == 998);
    assert(adxl345_raw_to_mg(-256) == -998);
    assert(tmp117_raw_to_centi_c(3200) == 2500);   /* 25.00 C */
    assert(tmp117_raw_to_centi_c(-1280) == -1000); /* -10.00 C */
}

int main(void) {
    test_crc16_vector();
    test_binary_roundtrip();
    test_csv_format();
    test_sensor_scaling();
    printf("PASS: test_protocol\n");
    return 0;
}

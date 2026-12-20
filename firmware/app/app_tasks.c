#include "app_tasks.h"
#include "anomaly.h"
#include "app_config.h"
#include "telemetry_protocol.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include <string.h>

typedef struct {
    uint32_t timestamp_ms;
    int16_t x_mg;
    int16_t y_mg;
    int16_t z_mg;
    bool valid;
} accel_msg_t;

typedef struct {
    uint32_t timestamp_ms;
    int16_t temp_centi_c;
    bool valid;
} temp_msg_t;

static app_context_t *g_ctx = NULL;
static QueueHandle_t g_accel_queue = NULL;
static QueueHandle_t g_temp_queue = NULL;
static TaskHandle_t g_h_accel = NULL;
static TaskHandle_t g_h_temp = NULL;
static TaskHandle_t g_h_agg = NULL;
static TaskHandle_t g_h_health = NULL;
static anomaly_config_t g_anomaly_cfg;

static void vSensorAccelTask(void *arg) {
    app_context_t *ctx = (app_context_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(APP_SAMPLE_PERIOD_MS);

    for (;;) {
        vTaskDelayUntil(&last_wake, period);

        adxl345_sample_t sample = { 0 };
        accel_msg_t msg = {
            .timestamp_ms = HAL_GetTick(),
            .x_mg = 0,
            .y_mg = 0,
            .z_mg = 0,
            .valid = false
        };

        if (adxl345_read_sample(&ctx->accel, &sample)) {
            msg.x_mg = sample.x_mg;
            msg.y_mg = sample.y_mg;
            msg.z_mg = sample.z_mg;
            msg.valid = true;
            ctx->accel_reads_ok++;
        }

        /* Non-blocking push keeps sampling cadence deterministic at 100 Hz */
        (void)xQueueSend(g_accel_queue, &msg, 0U);
    }
}

static void vSensorTempTask(void *arg) {
    app_context_t *ctx = (app_context_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(APP_SAMPLE_PERIOD_MS);

    for (;;) {
        vTaskDelayUntil(&last_wake, period);

        int16_t temp_cc = 0;
        temp_msg_t msg = {
            .timestamp_ms = HAL_GetTick(),
            .temp_centi_c = 0,
            .valid = false
        };

        if (tmp117_read_centi_c(&ctx->temp, &temp_cc)) {
            msg.temp_centi_c = temp_cc;
            msg.valid = true;
            ctx->temp_reads_ok++;
        }

        (void)xQueueSend(g_temp_queue, &msg, 0U);
    }
}

static void vTelemetryAggTask(void *arg) {
    app_context_t *ctx = (app_context_t *)arg;
    temp_msg_t latest_temp = { .timestamp_ms = 0U, .temp_centi_c = 0, .valid = false };
    uint8_t tx_frame[96];

    for (;;) {
        accel_msg_t amsg;
        /* Driven by the 100 Hz accelerometer stream */
        if (xQueueReceive(g_accel_queue, &amsg, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        /* Drain any newer temperature readings so we pair the freshest sample */
        temp_msg_t tmsg;
        while (xQueueReceive(g_temp_queue, &tmsg, 0U) == pdTRUE) {
            latest_temp = tmsg;
        }

        telemetry_sample_t sample;
        sample.timestamp_ms = amsg.timestamp_ms;
        sample.seq = (uint16_t)(ctx->seq_counter++ & 0xFFFFU);
        sample.accel_x_mg = amsg.x_mg;
        sample.accel_y_mg = amsg.y_mg;
        sample.accel_z_mg = amsg.z_mg;
        sample.temp_centi_c = latest_temp.temp_centi_c;
        sample.flags = 0U;

        if (!amsg.valid) {
            sample.flags |= TLM_FLAG_ACCEL_FAULT;
        }
        if (!latest_temp.valid) {
            sample.flags |= TLM_FLAG_TEMP_FAULT;
        }
        if (uart_dma_logger_is_high_water(&ctx->uart_logger)) {
            sample.flags |= TLM_FLAG_RB_HIGH_WATER;
        }

        uint8_t anomaly_reasons = anomaly_evaluate(&g_anomaly_cfg, &sample);
        if (anomaly_reasons != ANOMALY_NONE) {
            sample.flags |= TLM_FLAG_ANOMALY_ALERT;
            ctx->anomaly_count++;
        }

        size_t frame_len = 0U;
#if APP_TELEMETRY_BINARY_MODE
        frame_len = telemetry_encode_frame(&sample, tx_frame, sizeof(tx_frame));
#else
        frame_len = telemetry_encode_csv(&sample, (char *)tx_frame, sizeof(tx_frame));
#endif
        if (frame_len > 0U) {
            if (uart_dma_logger_enqueue_frame(&ctx->uart_logger, tx_frame, frame_len)) {
                ctx->frames_enqueued++;
            }
        }
    }
}

static void vHealthMonTask(void *arg) {
    app_context_t *ctx = (app_context_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(APP_HEALTH_PERIOD_MS);
    uint32_t max_idle_baseline = 1U;

    for (;;) {
        uint32_t prev_idle = ctx->idle_ticks;
        vTaskDelayUntil(&last_wake, period);
        uint32_t delta_idle = ctx->idle_ticks - prev_idle;

        if (delta_idle > max_idle_baseline) {
            max_idle_baseline = delta_idle;
        }
        uint32_t idle_pct = (delta_idle * 100U) / max_idle_baseline;
        if (idle_pct > 100U) {
            idle_pct = 100U;
        }
        ctx->last_cpu_busy_pct = 100U - idle_pct;

        /* Heartbeat LED toggle; inspect watermarks via SWD/debugger */
        if (ctx->led_port != NULL) {
            HAL_GPIO_TogglePin(ctx->led_port, ctx->led_pin);
        }

        (void)uxTaskGetStackHighWaterMark(g_h_accel);
        (void)uxTaskGetStackHighWaterMark(g_h_temp);
        (void)uxTaskGetStackHighWaterMark(g_h_agg);
        (void)uxTaskGetStackHighWaterMark(g_h_health);
    }
}

bool app_init(app_context_t *ctx,
              SPI_HandleTypeDef *hspi,
              GPIO_TypeDef *accel_cs_port,
              uint16_t accel_cs_pin,
              I2C_HandleTypeDef *hi2c,
              UART_HandleTypeDef *huart,
              GPIO_TypeDef *led_port,
              uint16_t led_pin) {
    if (ctx == NULL) {
        return false;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->led_port = led_port;
    ctx->led_pin = led_pin;
    g_ctx = ctx;

    anomaly_default_config(&g_anomaly_cfg);
    g_anomaly_cfg.accel_mag_max_mg = APP_ACCEL_MAG_LIMIT_MG;
    g_anomaly_cfg.accel_axis_max_mg = APP_ACCEL_AXIS_LIMIT_MG;
    g_anomaly_cfg.temp_min_centi_c = APP_TEMP_MIN_CENTI_C;
    g_anomaly_cfg.temp_max_centi_c = APP_TEMP_MAX_CENTI_C;

    bool ok = true;
    ok = uart_dma_logger_init(&ctx->uart_logger, huart) && ok;
    ok = adxl345_init(&ctx->accel, hspi, accel_cs_port, accel_cs_pin) && ok;
    ok = tmp117_init(&ctx->temp, hi2c, TMP117_I2C_ADDR_DEFAULT) && ok;
    return ok;
}

bool app_create_tasks(app_context_t *ctx) {
    g_accel_queue = xQueueCreate(APP_ACCEL_QUEUE_LEN, sizeof(accel_msg_t));
    g_temp_queue = xQueueCreate(APP_TEMP_QUEUE_LEN, sizeof(temp_msg_t));
    if ((g_accel_queue == NULL) || (g_temp_queue == NULL)) {
        return false;
    }

    BaseType_t rc = pdPASS;
    rc &= xTaskCreate(vSensorAccelTask, "Accel100Hz", APP_STACK_ACCEL_WORDS, ctx, APP_PRIO_ACCEL_TASK, &g_h_accel);
    rc &= xTaskCreate(vSensorTempTask, "Temp100Hz", APP_STACK_TEMP_WORDS, ctx, APP_PRIO_TEMP_TASK, &g_h_temp);
    rc &= xTaskCreate(vTelemetryAggTask, "TelemetryAgg", APP_STACK_AGG_WORDS, ctx, APP_PRIO_AGG_TASK, &g_h_agg);
    rc &= xTaskCreate(vHealthMonTask, "HealthMon", APP_STACK_HEALTH_WORDS, ctx, APP_PRIO_HEALTH_TASK, &g_h_health);
    return (rc == pdPASS);
}

void app_on_uart_tx_complete(UART_HandleTypeDef *huart) {
    if ((g_ctx != NULL) && (huart == g_ctx->uart_logger.huart)) {
        uart_dma_logger_on_tx_complete(&g_ctx->uart_logger);
    }
}

void app_on_uart_error(UART_HandleTypeDef *huart) {
    if ((g_ctx != NULL) && (huart == g_ctx->uart_logger.huart)) {
        uart_dma_logger_on_error(&g_ctx->uart_logger);
    }
}

/* FreeRTOS hooks */
void vApplicationIdleHook(void) {
    if (g_ctx != NULL) {
        g_ctx->idle_ticks++;
    }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)xTask;
    (void)pcTaskName;
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void) {
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

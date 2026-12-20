#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "adxl345.h"
#include "tmp117.h"
#include "uart_dma_logger.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    adxl345_t accel;
    tmp117_t temp;
    uart_dma_logger_t uart_logger;
    GPIO_TypeDef *led_port;
    uint16_t led_pin;
    volatile uint32_t seq_counter;
    volatile uint32_t accel_reads_ok;
    volatile uint32_t temp_reads_ok;
    volatile uint32_t frames_enqueued;
    volatile uint32_t anomaly_count;
    volatile uint32_t idle_ticks;
    volatile uint32_t last_cpu_busy_pct;
} app_context_t;

bool app_init(app_context_t *ctx,
              SPI_HandleTypeDef *hspi,
              GPIO_TypeDef *accel_cs_port,
              uint16_t accel_cs_pin,
              I2C_HandleTypeDef *hi2c,
              UART_HandleTypeDef *huart,
              GPIO_TypeDef *led_port,
              uint16_t led_pin);

bool app_create_tasks(app_context_t *ctx);

/* Hook into HAL callbacks */
void app_on_uart_tx_complete(UART_HandleTypeDef *huart);
void app_on_uart_error(UART_HandleTypeDef *huart);

#endif /* APP_TASKS_H */

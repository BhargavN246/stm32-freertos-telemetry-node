/**
 * Real-Time Multi-Sensor Telemetry & Edge Node
 * Target MCU: STM32F401RE / STM32F411RE (Nucleo-64)
 *
 * Peripheral Mapping (configured via STM32CubeMX):
 *  - SPI1:   PA5 (SCK), PA6 (MISO), PA7 (MOSI), PA4 (CS GPIO) -> ADXL345
 *  - I2C1:   PB8 (SCL), PB9 (SDA) @ 400 kHz Fast Mode         -> TMP117
 *  - USART2: PA2 (TX), PA3 (RX) @ 115200 bps, DMA1_Stream6    -> Host Telemetry
 *  - GPIO:   PA10 (optional) or PC13/PB0 status LED heartbeat
 *            (Note: if SPI1 uses PA5 for SCK, route heartbeat LED to an alternate pin e.g. PB0.)
 */

#include "app_tasks.h"

#include "FreeRTOS.h"
#include "task.h"

/* Provided by STM32CubeMX generated peripheral initialization */
extern SPI_HandleTypeDef hspi1;
extern I2C_HandleTypeDef hi2c1;
extern UART_HandleTypeDef huart2;
extern GPIO_TypeDef *g_accel_cs_port;
extern uint16_t g_accel_cs_pin;
extern GPIO_TypeDef *g_status_led_port;
extern uint16_t g_status_led_pin;

extern void HAL_Init(void);
extern void SystemClock_Config(void);
extern void MX_GPIO_Init(void);
extern void MX_DMA_Init(void);
extern void MX_SPI1_Init(void);
extern void MX_I2C1_Init(void);
extern void MX_USART2_UART_Init(void);

static app_context_t g_app_ctx;

int main(void) {
    HAL_Init();
    SystemClock_Config();

    MX_GPIO_Init();
    MX_DMA_Init();
    MX_SPI1_Init();
    MX_I2C1_Init();
    MX_USART2_UART_Init();

    (void)app_init(
        &g_app_ctx,
        &hspi1,
        g_accel_cs_port,
        g_accel_cs_pin,
        &hi2c1,
        &huart2,
        g_status_led_port,
        g_status_led_pin
    );

    if (!app_create_tasks(&g_app_ctx)) {
        for (;;) {
        }
    }

    vTaskStartScheduler();

    /* Scheduler never returns unless heap allocation failed */
    for (;;) {
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart) {
    app_on_uart_tx_complete(huart);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
    app_on_uart_error(huart);
}

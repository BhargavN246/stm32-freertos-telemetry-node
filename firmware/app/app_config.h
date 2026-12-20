#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Sampling & reporting rates */
#define APP_SAMPLE_RATE_HZ           100U
#define APP_SAMPLE_PERIOD_MS         (1000U / APP_SAMPLE_RATE_HZ)  /* 10 ms */
#define APP_HEALTH_PERIOD_MS         1000U

/* Telemetry wire format: 1 = binary CRC-16 framed (default), 0 = ASCII CSV */
#define APP_TELEMETRY_BINARY_MODE    1

/* UART configuration */
#define APP_UART_BAUDRATE            115200U

/* FreeRTOS task priorities (higher number = higher priority) */
#define APP_PRIO_ACCEL_TASK          (tskIDLE_PRIORITY + 4)
#define APP_PRIO_TEMP_TASK           (tskIDLE_PRIORITY + 3)
#define APP_PRIO_AGG_TASK            (tskIDLE_PRIORITY + 2)
#define APP_PRIO_HEALTH_TASK         (tskIDLE_PRIORITY + 1)

/* FreeRTOS task stack sizes (in words, 4 bytes per word on Cortex-M4) */
#define APP_STACK_ACCEL_WORDS        256U
#define APP_STACK_TEMP_WORDS         256U
#define APP_STACK_AGG_WORDS          384U
#define APP_STACK_HEALTH_WORDS       256U

/* Inter-task queue depth */
#define APP_ACCEL_QUEUE_LEN          16U
#define APP_TEMP_QUEUE_LEN           16U

/* Edge-side anomaly thresholds */
#define APP_ACCEL_MAG_LIMIT_MG       2500   /* 2.5 g */
#define APP_ACCEL_AXIS_LIMIT_MG      2200   /* 2.2 g */
#define APP_TEMP_MIN_CENTI_C         0      /* 0.00 C */
#define APP_TEMP_MAX_CENTI_C         4500   /* 45.00 C */

#endif /* APP_CONFIG_H */

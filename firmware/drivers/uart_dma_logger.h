#ifndef UART_DMA_LOGGER_H
#define UART_DMA_LOGGER_H

#include "ring_buffer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef STM32F401xE
#include "stm32f4xx_hal.h"
#elif defined(STM32F411xE)
#include "stm32f4xx_hal.h"
#else
#include "stm32_hal_stub.h"
#endif

/* Must be a power of two (absorbs multi-frame sensor bursts at 115200+ baud) */
#define UART_DMA_RING_CAPACITY  2048U
#define UART_DMA_HIGH_WATER_PCT 75U

typedef struct {
    UART_HandleTypeDef *huart;
    uint8_t storage[UART_DMA_RING_CAPACITY];
    ring_buffer_t rb;
    volatile bool dma_busy;
    volatile size_t active_chunk_len;
    volatile uint32_t tx_bytes_total;
    volatile uint32_t dma_kicks;
    volatile uint32_t dma_errors;
} uart_dma_logger_t;

bool uart_dma_logger_init(uart_dma_logger_t *logger, UART_HandleTypeDef *huart);

/**
 * Enqueues a complete packet into the ring buffer (all-or-nothing) and starts
 * a zero-copy DMA transfer if the UART TX stream is currently idle.
 * Safe to call from a single producer task.
 */
bool uart_dma_logger_enqueue_frame(uart_dma_logger_t *logger,
                                   const uint8_t *frame,
                                   size_t len);

/** Call from HAL_UART_TxCpltCallback() when the active DMA transfer completes. */
void uart_dma_logger_on_tx_complete(uart_dma_logger_t *logger);

/** Call from HAL_UART_ErrorCallback() to recover TX state after bus errors. */
void uart_dma_logger_on_error(uart_dma_logger_t *logger);

bool uart_dma_logger_is_high_water(const uart_dma_logger_t *logger);
uint32_t uart_dma_logger_dropped_packets(const uart_dma_logger_t *logger);

#endif /* UART_DMA_LOGGER_H */

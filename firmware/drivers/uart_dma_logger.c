#include "uart_dma_logger.h"

#if defined(STM32F401xE) || defined(STM32F411xE)
#define ENTER_CRITICAL()  uint32_t primask_ = __get_PRIMASK(); __disable_irq()
#define EXIT_CRITICAL()   if (primask_ == 0U) { __enable_irq(); }
#else
#define ENTER_CRITICAL()  do { } while (0)
#define EXIT_CRITICAL()   do { } while (0)
#endif

static void uart_dma_kick_locked(uart_dma_logger_t *logger) {
    if (logger->dma_busy) {
        return;
    }

    const uint8_t *ptr = NULL;
    size_t len = rb_peek_contiguous(&logger->rb, &ptr);
    if ((len == 0U) || (ptr == NULL)) {
        return;
    }

    /* Limit single DMA transfer to uint16_t max per STM32 HAL contract */
    if (len > 0xFFFFU) {
        len = 0xFFFFU;
    }

    logger->dma_busy = true;
    logger->active_chunk_len = len;
    logger->dma_kicks++;

    /*
     * Zero-copy DMA: transmit directly from the ring buffer slice.
     * The producer cannot overwrite [tail .. tail+len) until on_tx_complete()
     * consumes `active_chunk_len`.
     */
    HAL_StatusTypeDef st = HAL_UART_Transmit_DMA(logger->huart, (uint8_t *)ptr, (uint16_t)len);
    if (st != HAL_OK) {
        logger->dma_busy = false;
        logger->active_chunk_len = 0U;
        logger->dma_errors++;
    }
}

bool uart_dma_logger_init(uart_dma_logger_t *logger, UART_HandleTypeDef *huart) {
    if ((logger == NULL) || (huart == NULL)) {
        return false;
    }

    logger->huart = huart;
    logger->dma_busy = false;
    logger->active_chunk_len = 0U;
    logger->tx_bytes_total = 0U;
    logger->dma_kicks = 0U;
    logger->dma_errors = 0U;
    return rb_init(&logger->rb, logger->storage, UART_DMA_RING_CAPACITY);
}

bool uart_dma_logger_enqueue_frame(uart_dma_logger_t *logger,
                                   const uint8_t *frame,
                                   size_t len) {
    if ((logger == NULL) || (frame == NULL) || (len == 0U)) {
        return false;
    }

    bool ok = rb_write_all(&logger->rb, frame, len);

    ENTER_CRITICAL();
    uart_dma_kick_locked(logger);
    EXIT_CRITICAL();

    return ok;
}

void uart_dma_logger_on_tx_complete(uart_dma_logger_t *logger) {
    if (logger == NULL) {
        return;
    }

    ENTER_CRITICAL();
    size_t completed = logger->active_chunk_len;
    if (completed > 0U) {
        (void)rb_consume(&logger->rb, completed);
        logger->tx_bytes_total += (uint32_t)completed;
        logger->active_chunk_len = 0U;
    }
    logger->dma_busy = false;

    /* Immediately chain next contiguous chunk if more data arrived during DMA */
    uart_dma_kick_locked(logger);
    EXIT_CRITICAL();
}

void uart_dma_logger_on_error(uart_dma_logger_t *logger) {
    if (logger == NULL) {
        return;
    }

    ENTER_CRITICAL();
    logger->dma_errors++;
    logger->dma_busy = false;
    logger->active_chunk_len = 0U;
    uart_dma_kick_locked(logger);
    EXIT_CRITICAL();
}

bool uart_dma_logger_is_high_water(const uart_dma_logger_t *logger) {
    if (logger == NULL) {
        return false;
    }
    return rb_fill_percent(&logger->rb) >= UART_DMA_HIGH_WATER_PCT;
}

uint32_t uart_dma_logger_dropped_packets(const uart_dma_logger_t *logger) {
    if (logger == NULL) {
        return 0U;
    }
    return logger->rb.dropped_packets;
}

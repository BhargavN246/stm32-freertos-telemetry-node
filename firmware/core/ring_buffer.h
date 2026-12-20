#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Single-producer, single-consumer (SPSC) byte ring buffer.
 *
 * Designed for STM32 FreeRTOS producer tasks feeding a DMA-driven UART TX
 * consumer (ISR callback). Buffer capacity MUST be a power of two so index
 * wrapping reduces to a single bitwise mask.
 *
 * Concurrency contract:
 *  - Only the producer modifies `head` and `dropped_bytes`.
 *  - Only the consumer modifies `tail`.
 *  - `rb_peek_contiguous()` exposes the longest linear readable slice so the
 *    UART DMA controller can transmit directly from the ring buffer with zero
 *    intermediate copies.
 */
typedef struct {
    uint8_t *buffer;
    size_t capacity;
    size_t mask;
    volatile size_t head;
    volatile size_t tail;
    volatile size_t peak_used;
    volatile uint32_t dropped_bytes;
    volatile uint32_t dropped_packets;
} ring_buffer_t;

bool rb_init(ring_buffer_t *rb, uint8_t *storage, size_t capacity_pow2);
void rb_reset(ring_buffer_t *rb);

size_t rb_capacity(const ring_buffer_t *rb);
size_t rb_used(const ring_buffer_t *rb);
size_t rb_free(const ring_buffer_t *rb);
bool rb_is_empty(const ring_buffer_t *rb);
bool rb_is_full(const ring_buffer_t *rb);

/**
 * All-or-nothing frame write: writes `len` bytes if sufficient space exists;
 * otherwise leaves the buffer untouched and increments drop statistics.
 */
bool rb_write_all(ring_buffer_t *rb, const uint8_t *data, size_t len);

/** Writes as many bytes as fit; returns the number of bytes written. */
size_t rb_write_partial(ring_buffer_t *rb, const uint8_t *data, size_t len);

/** Copies up to `len` bytes out of the buffer and advances tail. */
size_t rb_read(ring_buffer_t *rb, uint8_t *out, size_t len);

/**
 * Returns a pointer and byte count to the longest contiguous unread region
 * starting at `tail` (does not advance `tail`). Ideal for zero-copy DMA TX.
 */
size_t rb_peek_contiguous(const ring_buffer_t *rb, const uint8_t **ptr_out);

/** Advances `tail` by up to `count` bytes after DMA transfer completion. */
size_t rb_consume(ring_buffer_t *rb, size_t count);

/** Returns occupancy percentage [0..100]. */
uint8_t rb_fill_percent(const ring_buffer_t *rb);

#ifdef __cplusplus
}
#endif

#endif /* RING_BUFFER_H */

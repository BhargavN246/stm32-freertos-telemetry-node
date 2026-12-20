#include "ring_buffer.h"

#include <string.h>

static bool is_power_of_two(size_t value) {
    return (value >= 2U) && ((value & (value - 1U)) == 0U);
}

static void rb_update_peak(ring_buffer_t *rb, size_t used) {
    if (used > rb->peak_used) {
        rb->peak_used = used;
    }
}

bool rb_init(ring_buffer_t *rb, uint8_t *storage, size_t capacity_pow2) {
    if ((rb == NULL) || (storage == NULL) || !is_power_of_two(capacity_pow2)) {
        return false;
    }

    rb->buffer = storage;
    rb->capacity = capacity_pow2;
    rb->mask = capacity_pow2 - 1U;
    rb->head = 0U;
    rb->tail = 0U;
    rb->peak_used = 0U;
    rb->dropped_bytes = 0U;
    rb->dropped_packets = 0U;
    return true;
}

void rb_reset(ring_buffer_t *rb) {
    if (rb == NULL) {
        return;
    }
    rb->head = 0U;
    rb->tail = 0U;
    rb->peak_used = 0U;
    rb->dropped_bytes = 0U;
    rb->dropped_packets = 0U;
}

size_t rb_capacity(const ring_buffer_t *rb) {
    return (rb != NULL) ? rb->capacity : 0U;
}

size_t rb_used(const ring_buffer_t *rb) {
    if (rb == NULL) {
        return 0U;
    }
    return rb->head - rb->tail;
}

size_t rb_free(const ring_buffer_t *rb) {
    if (rb == NULL) {
        return 0U;
    }
    return rb->capacity - rb_used(rb);
}

bool rb_is_empty(const ring_buffer_t *rb) {
    return (rb == NULL) || (rb->head == rb->tail);
}

bool rb_is_full(const ring_buffer_t *rb) {
    return (rb != NULL) && (rb_used(rb) == rb->capacity);
}

bool rb_write_all(ring_buffer_t *rb, const uint8_t *data, size_t len) {
    if ((rb == NULL) || ((data == NULL) && (len > 0U))) {
        return false;
    }
    if (len == 0U) {
        return true;
    }

    size_t used = rb->head - rb->tail;
    size_t free_space = rb->capacity - used;
    if (len > free_space) {
        rb->dropped_bytes += (uint32_t)len;
        rb->dropped_packets += 1U;
        return false;
    }

    size_t head_idx = rb->head & rb->mask;
    size_t first_chunk = rb->capacity - head_idx;
    if (first_chunk > len) {
        first_chunk = len;
    }

    memcpy(&rb->buffer[head_idx], data, first_chunk);
    if (len > first_chunk) {
        memcpy(&rb->buffer[0], data + first_chunk, len - first_chunk);
    }

    rb->head += len;
    rb_update_peak(rb, used + len);
    return true;
}

size_t rb_write_partial(ring_buffer_t *rb, const uint8_t *data, size_t len) {
    if ((rb == NULL) || (data == NULL) || (len == 0U)) {
        return 0U;
    }

    size_t used = rb->head - rb->tail;
    size_t free_space = rb->capacity - used;
    size_t to_write = (len < free_space) ? len : free_space;
    if (to_write < len) {
        rb->dropped_bytes += (uint32_t)(len - to_write);
    }
    if (to_write == 0U) {
        return 0U;
    }

    size_t head_idx = rb->head & rb->mask;
    size_t first_chunk = rb->capacity - head_idx;
    if (first_chunk > to_write) {
        first_chunk = to_write;
    }

    memcpy(&rb->buffer[head_idx], data, first_chunk);
    if (to_write > first_chunk) {
        memcpy(&rb->buffer[0], data + first_chunk, to_write - first_chunk);
    }

    rb->head += to_write;
    rb_update_peak(rb, used + to_write);
    return to_write;
}

size_t rb_read(ring_buffer_t *rb, uint8_t *out, size_t len) {
    if ((rb == NULL) || (out == NULL) || (len == 0U)) {
        return 0U;
    }

    size_t used = rb->head - rb->tail;
    size_t to_read = (len < used) ? len : used;
    if (to_read == 0U) {
        return 0U;
    }

    size_t tail_idx = rb->tail & rb->mask;
    size_t first_chunk = rb->capacity - tail_idx;
    if (first_chunk > to_read) {
        first_chunk = to_read;
    }

    memcpy(out, &rb->buffer[tail_idx], first_chunk);
    if (to_read > first_chunk) {
        memcpy(out + first_chunk, &rb->buffer[0], to_read - first_chunk);
    }

    rb->tail += to_read;
    return to_read;
}

size_t rb_peek_contiguous(const ring_buffer_t *rb, const uint8_t **ptr_out) {
    if ((rb == NULL) || (ptr_out == NULL)) {
        return 0U;
    }

    size_t used = rb->head - rb->tail;
    if (used == 0U) {
        *ptr_out = NULL;
        return 0U;
    }

    size_t tail_idx = rb->tail & rb->mask;
    size_t linear = rb->capacity - tail_idx;
    if (linear > used) {
        linear = used;
    }

    *ptr_out = &rb->buffer[tail_idx];
    return linear;
}

size_t rb_consume(ring_buffer_t *rb, size_t count) {
    if (rb == NULL) {
        return 0U;
    }
    size_t used = rb->head - rb->tail;
    size_t to_consume = (count < used) ? count : used;
    rb->tail += to_consume;
    return to_consume;
}

uint8_t rb_fill_percent(const ring_buffer_t *rb) {
    if ((rb == NULL) || (rb->capacity == 0U)) {
        return 0U;
    }
    size_t used = rb_used(rb);
    return (uint8_t)((used * 100U) / rb->capacity);
}

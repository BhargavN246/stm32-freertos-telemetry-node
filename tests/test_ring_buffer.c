#include "ring_buffer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_init_and_basic_io(void) {
    uint8_t storage[16];
    ring_buffer_t rb;

    assert(!rb_init(&rb, storage, 10)); /* Not power of two */
    assert(rb_init(&rb, storage, sizeof(storage)));
    assert(rb_is_empty(&rb));
    assert(!rb_is_full(&rb));
    assert(rb_free(&rb) == 16);

    const uint8_t msg[] = "hello!";
    assert(rb_write_all(&rb, msg, 6));
    assert(rb_used(&rb) == 6);
    assert(rb_free(&rb) == 10);

    uint8_t out[16] = { 0 };
    assert(rb_read(&rb, out, 6) == 6);
    assert(memcmp(out, msg, 6) == 0);
    assert(rb_is_empty(&rb));
}

static void test_wraparound_and_dma_peek(void) {
    uint8_t storage[8];
    ring_buffer_t rb;
    assert(rb_init(&rb, storage, sizeof(storage)));

    const uint8_t p1[6] = { 1, 2, 3, 4, 5, 6 };
    assert(rb_write_all(&rb, p1, 6));
    assert(rb_consume(&rb, 5) == 5); /* tail=5, head=6 */

    const uint8_t p2[5] = { 7, 8, 9, 10, 11 }; /* wraps across end */
    assert(rb_write_all(&rb, p2, 5));
    assert(rb_used(&rb) == 6);

    const uint8_t *ptr = NULL;
    size_t chunk1 = rb_peek_contiguous(&rb, &ptr);
    assert(chunk1 == 3); /* indices 5,6,7 */
    assert(ptr[0] == 6 && ptr[1] == 7 && ptr[2] == 8);
    assert(rb_consume(&rb, chunk1) == 3);

    size_t chunk2 = rb_peek_contiguous(&rb, &ptr);
    assert(chunk2 == 3); /* indices 0,1,2 */
    assert(ptr[0] == 9 && ptr[1] == 10 && ptr[2] == 11);
    assert(rb_consume(&rb, chunk2) == 3);
    assert(rb_is_empty(&rb));
}

static void test_overflow_drops_cleanly(void) {
    uint8_t storage[8];
    ring_buffer_t rb;
    assert(rb_init(&rb, storage, sizeof(storage)));

    const uint8_t full[6] = { 0xA, 0xB, 0xC, 0xD, 0xE, 0xF };
    assert(rb_write_all(&rb, full, 6));

    const uint8_t too_big[4] = { 1, 2, 3, 4 };
    assert(!rb_write_all(&rb, too_big, 4));
    assert(rb.dropped_packets == 1U);
    assert(rb.dropped_bytes == 4U);
    assert(rb_used(&rb) == 6U); /* untouched */
    assert(rb.peak_used == 6U);
    assert(rb_fill_percent(&rb) == 75U);
}

int main(void) {
    test_init_and_basic_io();
    test_wraparound_and_dma_peek();
    test_overflow_drops_cleanly();
    printf("PASS: test_ring_buffer\n");
    return 0;
}

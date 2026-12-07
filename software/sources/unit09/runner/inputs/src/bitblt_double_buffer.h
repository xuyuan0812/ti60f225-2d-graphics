/* Safe A-group double-buffer state, independent of BSP and RTL. */
#ifndef BITBLT_DOUBLE_BUFFER_H
#define BITBLT_DOUBLE_BUFFER_H

#include <stdbool.h>
#include <stdint.h>

#include "bitblt_driver.h"

typedef struct {
    blt_mmio_t mmio;
    uint32_t front_addr;
    uint32_t back_addr;
    uint32_t pending_addr;
    bool initialized;
    bool flip_pending;
} blt_double_buffer_t;

/*
 * Set up software ownership of two distinct framebuffer addresses.
 * A device without CAPS.Display is rejected before this function can write any
 * display register; this is the required behaviour for the current board.
 */
blt_result_t blt_double_buffer_init(blt_double_buffer_t *buffers,
                                    const blt_mmio_t *mmio,
                                    uint32_t caps,
                                    uint32_t frame_a,
                                    uint32_t frame_b);

/* Request that the display switch to the completed back buffer at VBlank. */
blt_result_t blt_double_buffer_request_flip(blt_double_buffer_t *buffers);

/* Poll a requested flip; ownership changes only after DONE and ACTIVE match. */
blt_result_t blt_double_buffer_poll_flip(blt_double_buffer_t *buffers);

#endif /* BITBLT_DOUBLE_BUFFER_H */

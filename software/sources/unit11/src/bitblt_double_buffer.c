#include "bitblt_double_buffer.h"

blt_result_t blt_double_buffer_init(blt_double_buffer_t *buffers,
                                    const blt_mmio_t *mmio,
                                    uint32_t caps,
                                    uint32_t frame_a,
                                    uint32_t frame_b)
{
    if (buffers == NULL || mmio == NULL || mmio->read == NULL ||
        mmio->write == NULL) {
        return BLT_ERR_NULL;
    }

    buffers->initialized = false;
    buffers->flip_pending = false;
    buffers->front_addr = 0u;
    buffers->back_addr = 0u;
    buffers->pending_addr = 0u;

    if ((caps & BITBLT_CAP_DISPLAY) == 0u) {
        return BLT_ERR_UNSUPPORTED;
    }

    if (frame_a == 0u || frame_b == 0u || frame_a == frame_b) {
        return BLT_ERR_GEOMETRY;
    }

    buffers->mmio = *mmio;
    buffers->front_addr = frame_a;
    buffers->back_addr = frame_b;
    buffers->initialized = true;
    return BLT_OK;
}

blt_result_t blt_double_buffer_request_flip(blt_double_buffer_t *buffers)
{
    if (buffers == NULL) {
        return BLT_ERR_NULL;
    }
    if (!buffers->initialized) {
        return BLT_ERR_UNSUPPORTED;
    }
    if (buffers->flip_pending) {
        return BLT_ERR_BUSY;
    }

    buffers->mmio.write(buffers->mmio.ctx, BLT_REG_DISP_NEXT_ADDR,
                        buffers->back_addr);
    buffers->mmio.write(buffers->mmio.ctx, BLT_REG_DISP_FLIP,
                        BLT_DISP_FLIP_REQUEST);
    buffers->pending_addr = buffers->back_addr;
    buffers->flip_pending = true;
    return BLT_OK;
}

blt_result_t blt_double_buffer_poll_flip(blt_double_buffer_t *buffers)
{
    uint32_t status;
    uint32_t active_addr;
    uint32_t old_front;

    if (buffers == NULL) {
        return BLT_ERR_NULL;
    }
    if (!buffers->initialized) {
        return BLT_ERR_UNSUPPORTED;
    }
    if (!buffers->flip_pending) {
        return BLT_ERR_BUSY;
    }

    status = buffers->mmio.read(buffers->mmio.ctx, BLT_REG_DISP_STATUS);
    if ((status & (BLT_DISP_ERROR | BLT_DISP_UNDERFLOW)) != 0u) {
        /* Preserve pending, both owners and the hardware error evidence. */
        return BLT_ERR_DISPLAY;
    }
    if ((status & BLT_DISP_FLIP_DONE) == 0u || (status & BLT_DISP_PENDING) != 0u) {
        return BLT_ERR_BUSY;
    }

    active_addr = buffers->mmio.read(buffers->mmio.ctx,
                                     BLT_REG_DISP_ACTIVE_ADDR);
    if (active_addr != buffers->pending_addr) {
        return BLT_ERR_BUSY;
    }

    buffers->mmio.write(buffers->mmio.ctx, BLT_REG_DISP_STATUS,
                        BLT_DISP_FLIP_DONE);
    old_front = buffers->front_addr;
    buffers->front_addr = buffers->pending_addr;
    buffers->back_addr = old_front;
    buffers->pending_addr = 0u;
    buffers->flip_pending = false;
    return BLT_OK;
}

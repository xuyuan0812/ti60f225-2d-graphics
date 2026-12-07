/*
 * APB3 driver for the 2D graphics and display engine.
 *
 * Identification:
 *   ID is read at offset 0x30 and CAPS at offset 0x34.
 *   The default initializer selects Fill, Copy and Display.
 *   Staged initialization selects the requested capability subset.
 *
 * Command submission:
 *   Source and destination rectangles are validated before register writes.
 *   An accepted command writes CTRL.START once.
 *   Completion polling reads device status and error registers.
 *
 * Buffer ownership:
 *   The caller retains source and destination storage during a command.
 *   Device completion releases those references for reuse.
 *   A polling timeout preserves command and buffer ownership.
 *
 * Cache visibility is supplied by the platform's DMA handoff functions.
 * Drawing and display errors propagate through the common result codes.
 * Register access uses the MMIO callbacks supplied during initialization.
 *
 */

#include "bitblt_driver.h"

/* Single owner of the identified device.  Static so the driver stays BSS only:
   no allocation, no BSP, safe to call before/after bsp_init(). */
static struct {
    bool initialized;
    uint32_t id;
    uint32_t caps;
    blt_mmio_t mmio;
} g_blt;

static uint32_t g_start_writes;
bool blt_driver_bound_to(const blt_mmio_t*m){return m&&g_blt.initialized&&m->read==g_blt.mmio.read&&m->write==g_blt.mmio.write&&m->ctx==g_blt.mmio.ctx;}
uint32_t blt_driver_start_writes(void){return g_start_writes;}

static void blt_driver_forget(void)
{
    g_blt.initialized = false;
    g_blt.id = 0u;
    g_blt.caps = 0u;
    g_blt.mmio.read = NULL;
    g_blt.mmio.write = NULL;
    g_blt.mmio.ctx = NULL;
}

blt_result_t blt_driver_init(const blt_mmio_t *mmio)
{
    return blt_driver_init_caps(mmio, BITBLT_CAP_REQUIRED);
}

blt_result_t blt_driver_init_caps(const blt_mmio_t *mmio,
                                 uint32_t required_caps)
{
    uint32_t id;
    uint32_t caps;

    /*
     * Forget previous state before touching the bus.  A later failure must
     * never leave `blt_driver_ready()` true from an earlier success.
     */
    blt_driver_forget();

    if (mmio == NULL || mmio->read == NULL || mmio->write == NULL) {
        return BLT_ERR_NULL;
    }

    id = mmio->read(mmio->ctx, BITBLT_REG_ID);

    /* Record what answered, even when it is the wrong device: the UART report
       should show the real value instead of a misleading zero. */
    g_blt.id = id;

    if (id != BITBLT_ID_VALUE) {
        /* Something else answers at this APB3 offset: stop before CAPS and
           definitely before any write. */
        return BLT_ERR_BAD_ID;
    }

    caps = mmio->read(mmio->ctx, BITBLT_REG_CAPS);

    /* Keep what was observed even when the device is not usable, so the UART
       report in main.c can print the real ID/CAPS of the hardware. */
    g_blt.caps = caps;
    g_blt.mmio = *mmio;

    if ((caps & required_caps) != required_caps) {
        return BLT_ERR_UNSUPPORTED;
    }

    g_blt.initialized = true;
    return BLT_OK;
}

bool blt_driver_ready(void)
{
    return g_blt.initialized;
}

uint32_t blt_driver_id(void)
{
    return g_blt.id;
}

uint32_t blt_driver_caps(void)
{
    return g_blt.caps;
}

bool blt_caps_has_fill(uint32_t caps)
{
    return (caps & BITBLT_CAP_FILL) != 0u;
}

bool blt_caps_has_copy(uint32_t caps)
{
    return (caps & BITBLT_CAP_COPY) != 0u;
}

bool blt_caps_has_display(uint32_t caps)
{
    return (caps & BITBLT_CAP_DISPLAY) != 0u;
}

/* -------------------------------------------------------- command path -- */

/*
 * Bounding length of a transfer in bytes, exactly as the register map defines
 * it:
 *
 *     length = 2 * ((height - 1) * stride + width)
 *
 * The end address is exclusive.  The arithmetic is done in 64 bits on purpose:
 * 65534 * 65535 already exceeds 32 bits, and the register map asks for a wide
 * temporary precisely so that check cannot wrap.
 */
static uint64_t blt_rect_bytes(uint16_t stride, uint16_t width, uint16_t height)
{
    return UINT64_C(2) *
           (((uint64_t)(height - 1u) * (uint64_t)stride) + (uint64_t)width);
}

/*
 * Validate a rectangle against the DDR graphics window.
 * Alignment and range checks return their respective device error codes.
 * The caller supplies pixel dimensions and row stride.
 */
static blt_result_t blt_check_rect(uint32_t addr, uint16_t stride,
                                   uint16_t width, uint16_t height)
{
    uint64_t end;
    uint64_t slot_end;

    if ((addr & 1u) != 0u) {
        return BLT_ERR_ALIGNMENT;
    }

    end = (uint64_t)addr + blt_rect_bytes(stride, width, height);

    if ((uint64_t)addr < (uint64_t)BLT_FRAME_A_BASE ||
        (uint64_t)addr >= (uint64_t)BLT_GRAPHICS_END) {
        return BLT_ERR_RANGE;
    }

    if (addr < BLT_FRAME_B_BASE) {
        slot_end = BLT_FRAME_B_BASE;
    } else if (addr < BLT_ASSET_BASE) {
        slot_end = BLT_ASSET_BASE;
    } else {
        slot_end = BLT_GRAPHICS_END;
    }
    if (end > slot_end) {
        return BLT_ERR_RANGE;
    }

    return BLT_OK;
}

/*
 * True when the two bounding rectangles intersect.  The register map refuses an
 * overlapping copy unconditionally, "including the case where only the gaps
 * between rows overlap", so this compares whole bounding rectangles rather than
 * individual rows.  Touching rectangles are fine: the intervals are half open.
 */
static bool blt_rects_overlap(uint32_t src_addr, uint16_t src_stride,
                              uint32_t dst_addr, uint16_t dst_stride,
                              uint16_t width, uint16_t height)
{
    uint64_t src_bytes = blt_rect_bytes(src_stride, width, height);
    uint64_t dst_bytes = blt_rect_bytes(dst_stride, width, height);

    if (dst_addr >= src_addr) {
        return ((uint64_t)dst_addr - (uint64_t)src_addr) < src_bytes;
    }
    return ((uint64_t)src_addr - (uint64_t)dst_addr) < dst_bytes;
}

/* Translate the shared hardware ERROR_CODE into the software status code. */
static blt_result_t blt_map_hw_error(uint32_t code)
{
    switch (code) {
    case BLT_HWERR_COMMAND:   return BLT_ERR_UNSUPPORTED;
    case BLT_HWERR_GEOMETRY:  return BLT_ERR_GEOMETRY;
    case BLT_HWERR_ALIGNMENT: return BLT_ERR_ALIGNMENT;
    case BLT_HWERR_RANGE:     return BLT_ERR_RANGE;
    case BLT_HWERR_OVERLAP:   return BLT_ERR_OVERLAP;
    case BLT_HWERR_BUS:       return BLT_ERR_BUS;
    case BLT_HWERR_NOT_READY: return BLT_ERR_BUSY;
    default:
        /* NONE with ERROR set is a contract violation, not a success. */
        return BLT_ERR_HW;
    }
}

/*
 * Refuse to touch the parameter registers while a task is running.
 *
 * The register map is explicit: changing CMD..ALPHA with BUSY set is an error
 * that must not disturb the running task.  So this runs *before* the first
 * parameter write, not after it.
 */
static blt_result_t blt_driver_require_idle(void)
{
    uint32_t status = g_blt.mmio.read(g_blt.mmio.ctx, BITBLT_REG_STATUS);

    return ((status & BITBLT_STATUS_BUSY) != 0u) ? BLT_ERR_BUSY : BLT_OK;
}

/*
 * Write CMD, write START, then wait.  Every parameter write has to be in place
 * before this runs, because START latches the whole parameter set at once.
 */
static blt_result_t blt_driver_submit(uint32_t cmd, uint32_t max_polls)
{
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_CMD, cmd);
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_CTRL, BITBLT_CTRL_START);
    ++g_start_writes;

    return blt_driver_wait(max_polls);
}

blt_result_t blt_driver_wait(uint32_t max_polls)
{
    uint32_t poll;

    if (!g_blt.initialized) {
        return BLT_ERR_UNSUPPORTED;
    }

    for (poll = 0u; poll < max_polls; poll++) {
        uint32_t status = g_blt.mmio.read(g_blt.mmio.ctx, BITBLT_REG_STATUS);

        if ((status & BITBLT_STATUS_ERROR) != 0u) {
            return blt_map_hw_error(
                g_blt.mmio.read(g_blt.mmio.ctx, BITBLT_REG_ERROR_CODE));
        }
        if ((status & BITBLT_STATUS_DONE) != 0u) {
            return BLT_OK;
        }
    }

    /*
     * Deliberately no write here.  The task may still be running, and nothing
     * in the register map lets software cancel it; the caller keeps ownership
     * and decides whether to wait again.
     */
    return BLT_ERR_TIMEOUT;
}

blt_result_t blt_driver_fill(uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height, uint16_t color,
                             uint32_t max_polls)
{
    blt_result_t rc;

    if (!g_blt.initialized || !blt_caps_has_fill(g_blt.caps)) {
        return BLT_ERR_UNSUPPORTED;
    }
    if (width == 0u || height == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    if (dst_stride < width) {
        return BLT_ERR_STRIDE;
    }
    rc = blt_check_rect(dst_addr, dst_stride, width, height);
    if (rc != BLT_OK) {
        return rc;
    }
    rc = blt_driver_require_idle();
    if (rc != BLT_OK) {
        return rc;
    }

    /* A fill ignores SRC_ADDR and SRC_STRIDE, so DST_STRIDE alone is packed. */
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_DST_ADDR, dst_addr);
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_STRIDE, (uint32_t)dst_stride);
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_RECT_SIZE,
                     blt_pack_u16(width, height));
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_COLOR, (uint32_t)color);

    return blt_driver_submit(BITBLT_CMD_FILL, max_polls);
}

static blt_result_t blt_driver_copy_command(
    uint32_t cmd, uint32_t required_caps,
    uint32_t src_addr, uint16_t src_stride,
    uint32_t dst_addr, uint16_t dst_stride,
    uint16_t width, uint16_t height,
    uint16_t colorkey, uint8_t alpha, uint32_t max_polls)
{
    blt_result_t rc;

    if (!g_blt.initialized ||
        (g_blt.caps & required_caps) != required_caps) {
        return BLT_ERR_UNSUPPORTED;
    }
    if (width == 0u || height == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    /* A copy checks both descriptions; a fill only checks the destination. */
    if (src_stride < width || dst_stride < width) {
        return BLT_ERR_STRIDE;
    }
    rc = blt_check_rect(src_addr, src_stride, width, height);
    if (rc != BLT_OK) {
        return rc;
    }
    rc = blt_check_rect(dst_addr, dst_stride, width, height);
    if (rc != BLT_OK) {
        return rc;
    }
    if (blt_rects_overlap(src_addr, src_stride, dst_addr, dst_stride,
                          width, height)) {
        return BLT_ERR_OVERLAP;
    }
    rc = blt_driver_require_idle();
    if (rc != BLT_OK) {
        return rc;
    }

    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_SRC_ADDR, src_addr);
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_DST_ADDR, dst_addr);
    /* Source stride in the high half, destination stride in the low half. */
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_STRIDE,
                     blt_pack_u16(dst_stride, src_stride));
    g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_RECT_SIZE,
                     blt_pack_u16(width, height));

    if (cmd == BITBLT_CMD_COLORKEY || cmd == BITBLT_CMD_KEY_ALPHA) {
        g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_COLORKEY,
                         (uint32_t)colorkey);
    }
    if (cmd == BITBLT_CMD_ALPHA || cmd == BITBLT_CMD_KEY_ALPHA) {
        g_blt.mmio.write(g_blt.mmio.ctx, BITBLT_REG_ALPHA, (uint32_t)alpha);
    }
    return blt_driver_submit(cmd, max_polls);
}

blt_result_t blt_driver_copy(uint32_t src_addr, uint16_t src_stride,
                             uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height,
                             uint32_t max_polls)
{
    return blt_driver_copy_command(BITBLT_CMD_COPY, BITBLT_CAP_COPY,
        src_addr, src_stride, dst_addr, dst_stride,
        width, height, 0u, 0u, max_polls);
}

blt_result_t blt_driver_colorkey(uint32_t src_addr, uint16_t src_stride,
                                uint32_t dst_addr, uint16_t dst_stride,
                                uint16_t width, uint16_t height,
                                uint16_t colorkey, uint32_t max_polls)
{
    return blt_driver_copy_command(BITBLT_CMD_COLORKEY, BITBLT_CAP_COLORKEY,
        src_addr, src_stride, dst_addr, dst_stride,
        width, height, colorkey, 0u, max_polls);
}

blt_result_t blt_driver_alpha(uint32_t src_addr, uint16_t src_stride,
                             uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height,
                             uint8_t alpha, uint32_t max_polls)
{
    return blt_driver_copy_command(BITBLT_CMD_ALPHA, BITBLT_CAP_ALPHA,
        src_addr, src_stride, dst_addr, dst_stride,
        width, height, 0u, alpha, max_polls);
}

blt_result_t blt_driver_key_alpha(uint32_t src_addr, uint16_t src_stride,
                                 uint32_t dst_addr, uint16_t dst_stride,
                                 uint16_t width, uint16_t height,
                                 uint16_t colorkey, uint8_t alpha,
                                 uint32_t max_polls)
{
    return blt_driver_copy_command(BITBLT_CMD_KEY_ALPHA,
        BITBLT_CAP_COLORKEY | BITBLT_CAP_ALPHA,
        src_addr, src_stride, dst_addr, dst_stride,
        width, height, colorkey, alpha, max_polls);
}

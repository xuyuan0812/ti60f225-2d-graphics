/*
 * APB3 BitBlt accelerator driver.
 *
 * Register addressing
 * -------------------
 * BITBLT_BASE is 0xF8100100 in the SoC user window.
 * ID is at offset 0x30, with value 0x424C5431.
 * CAPS is at offset 0x34.
 * Register offsets are shared with the graphics RTL.
 *
 * Capabilities
 * ------------
 * Device feature bits describe Fill, Copy and display support.
 * Additional bits select ColorKey, Alpha and combined blending.
 * The default initializer selects Fill, Copy and Display.
 * Staged initialization selects the requested capability subset.
 *
 * Command submission
 * ------------------
 * Validate dimensions, stride, alignment and memory range.
 * Latch the accepted geometry and command parameters.
 * Write CTRL.START once for each accepted command.
 * Poll STATUS for device completion or an error result.
 * DONE and ERROR follow the shared status-register definitions.
 * Return results through the common blt_result_t codes.
 *
 * Pixel storage
 * -------------
 * RGB565 uses two bytes per pixel.
 * Source addresses refer to GPU-visible storage.
 * Destination addresses refer to the selected drawing buffer.
 * Rectangles stay inside their graphics-memory regions.
 * Copy commands use nonoverlapping source and destination rectangles.
 * The platform establishes cache visibility before starting DMA.
 * The caller retains referenced buffers while a task is active.
 * Device completion releases those references for reuse.
 * A polling timeout preserves the command and buffer ownership.
 *
 * MMIO integration
 * ----------------
 * blt_mmio_t supplies 32-bit read and write callbacks.
 * The driver uses platform-independent register definitions.
 * The board binds callbacks to its APB register window.
 * The callbacks establish the required I/O ordering.
 *
 * Display buffers are managed by bitblt_double_buffer.c.
 * Polling limits are supplied per command by the caller.
 */

#ifndef BITBLT_DRIVER_H
#define BITBLT_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#include "bitblt_cpu.h"
#include "bitblt_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------- v1 register offsets --- */

/** APB3 base address of the BitBlt accelerator (fixed by the team mapping). */
#define BITBLT_BASE BLT_BASE

/** Offset from IO_APB_SLAVE_0_INPUT (0xF8100000) on the Ti60F225 SoC. */
#define BITBLT_APB_SLAVE_OFFSET BLT_APB_SLAVE_OFFSET

/** Control register; writing CTRL.START submits the programmed task. */
#define BITBLT_REG_CTRL BLT_REG_CTRL

/** Graphics commands and completion status use the APB3 register map. */
#define BITBLT_REG_CMD BLT_REG_CMD
#define BITBLT_REG_STATUS BLT_REG_STATUS

/** Identification register; fixed by the team mapping. */
#define BITBLT_REG_ID BLT_REG_ID

/** Capability register; fixed by the team mapping. */
#define BITBLT_REG_CAPS BLT_REG_CAPS

/*
 * Command registers for Fill, Copy, ColorKey, Alpha and combined blending.
 * Set source, destination, geometry and pixel parameters before CTRL.START.
 * STATUS and ERROR_CODE report completion and task errors.
 */
#define BITBLT_REG_SRC_ADDR BLT_REG_SRC_ADDR
#define BITBLT_REG_DST_ADDR BLT_REG_DST_ADDR
#define BITBLT_REG_RECT_SIZE BLT_REG_RECT_SIZE
#define BITBLT_REG_STRIDE BLT_REG_STRIDE
#define BITBLT_REG_COLOR BLT_REG_COLOR
#define BITBLT_REG_COLORKEY BLT_REG_COLORKEY
#define BITBLT_REG_ALPHA BLT_REG_ALPHA
#define BITBLT_REG_ERROR_CODE BLT_REG_ERROR_CODE

/** STATUS bit0: a task is running. */
#define BITBLT_STATUS_BUSY BLT_STATUS_BUSY

/** STATUS bit1: the task finished successfully (write 1 to clear). */
#define BITBLT_STATUS_DONE BLT_STATUS_DONE

/** STATUS bit2: the task failed; read ERROR_CODE for the reason (W1C). */
#define BITBLT_STATUS_ERROR BLT_STATUS_ERROR

/** CMD value for a hardware rectangle fill. */
#define BITBLT_CMD_FILL BLT_CMD_FILL

/** CMD value for a hardware non-overlapping rectangle copy. */
#define BITBLT_CMD_COPY BLT_CMD_COPY

#define BITBLT_CMD_COLORKEY BLT_CMD_COLORKEY
#define BITBLT_CMD_ALPHA BLT_CMD_ALPHA
#define BITBLT_CMD_KEY_ALPHA BLT_CMD_KEY_ALPHA

/** Expected content of BITBLT_REG_ID ("B","L","T","1" little endian). */
#define BITBLT_ID_VALUE BLT_ID_V1

/** CAPS bit0: hardware rectangle fill available. */
#define BITBLT_CAP_FILL BLT_CAP_FILL

/** CAPS bit1: hardware non-overlapping rectangle copy available. */
#define BITBLT_CAP_COPY BLT_CAP_COPY

#define BITBLT_CAP_COLORKEY BLT_CAP_COLORKEY
#define BITBLT_CAP_ALPHA BLT_CAP_ALPHA

/** CAPS bit4: hardware display / buffer flip control available. */
#define BITBLT_CAP_DISPLAY BLT_CAP_DISPLAY

/**
 * Required capability mask for Fill, Copy and Display: 0x13.
 * The supplied hardware reports CAPS=0x00000dff, including this mask.
 */
#define BITBLT_CAP_REQUIRED BLT_CAP_REQUIRED

/* Write this CTRL bit after setting all parameters to launch one task.
   Completion and error are reported through STATUS. */
#define BITBLT_CTRL_START BLT_CTRL_START

/* ------------------------------------------------------------ MMIO ---- */

/**
 * Read 32 bits from the accelerator window.
 *
 * @param ctx    opaque pointer supplied in `blt_mmio_t.ctx`
 * @param offset byte offset relative to BITBLT_BASE (not an absolute address)
 */
typedef uint32_t (*blt_mmio_read_fn)(void *ctx, uint32_t offset);

/**
 * Write 32 bits to the accelerator window.
 *
 * @param ctx    opaque pointer supplied in `blt_mmio_t.ctx`
 * @param offset byte offset relative to BITBLT_BASE
 * @param value  value to store
 */
typedef void (*blt_mmio_write_fn)(void *ctx, uint32_t offset, uint32_t value);

/**
 * Register access back end.  The board build fills this with read_u32/write_u32
 * closures over BITBLT_BASE; the host tests fill it with a fake register array.
 */
typedef struct {
    blt_mmio_read_fn read;    /**< required, must not be NULL */
    blt_mmio_write_fn write;  /**< required, must not be NULL */
    void *ctx;                /**< passed back to both callbacks */
} blt_mmio_t;

/* ---------------------------------------------------------- driver ---- */

/**
 * Identify the accelerator and decide whether it is usable.
 *
 * Reads BITBLT_REG_ID and, when the identity matches, BITBLT_REG_CAPS.
 * This function never writes a register: a device that reports CAPS = 0 is
 * left completely untouched, exactly like the hardware available today.
 *
 * On success the driver caches ID and CAPS and `blt_driver_ready()` returns
 * true.  On any failure the cached state is cleared first, so a previously
 * successful initialisation can never make a failed one look ready.
 *
 * @return BLT_OK                      identity and all required caps present
 *         BLT_ERR_NULL                @p mmio, its read or its write is NULL
 *         BLT_ERR_BAD_ID              ID register is not BITBLT_ID_VALUE
 *         BLT_ERR_UNSUPPORTED         CAPS lacks Fill, Copy or Display
 */
blt_result_t blt_driver_init(const blt_mmio_t *mmio);

/**
 * Identification for a staged integration test. Only the caller-selected
 * capabilities are required; the complete demo still uses blt_driver_init().
 * A zero mask probes identity only, including hardware whose CAPS is zero.
 * Both initialisers read only, never write CTRL, and clear stale ready state.
 * Success does not implement Fill/Copy or provide a register-write API.
 */
blt_result_t blt_driver_init_caps(const blt_mmio_t *mmio,
                                 uint32_t required_caps);

/** True after either initialiser succeeds for its selected capability mask. */
bool blt_driver_ready(void);

/** ID value read by the last successful or failed identification step. */
uint32_t blt_driver_id(void);

/** CAPS value read by the last identification step (0 if CAPS was not read). */
uint32_t blt_driver_caps(void);

/** True when @p caps advertises hardware rectangle fill (CAPS bit0). */
bool blt_caps_has_fill(uint32_t caps);

/** True when @p caps advertises hardware rectangle copy (CAPS bit1). */
bool blt_caps_has_copy(uint32_t caps);

/** True when @p caps advertises hardware display control (CAPS bit4). */
bool blt_caps_has_display(uint32_t caps);

/* ---------------------------------------------------- command path ---- */

/**
 * Default polling budget for a hardware task.
 *
 * A 640x480 RGB565 fill moves about 600 KiB, so a real transfer needs far more
 * than one poll.  The budget exists so the CPU can never hang forever when the
 * DDR path is dead: exhausting it returns BLT_ERR_TIMEOUT and leaves the engine
 * alone, because on this design a timeout is not a cancel.
 */
#define BLT_DRIVER_POLL_DEFAULT UINT32_C(1000000)

/**
 * Ask the accelerator to fill a rectangle with one RGB565 colour, then wait.
 *
 * All arguments describe the DRAM side of the transfer, never host memory:
 * @p dst_addr is the absolute address of the rectangle's top-left pixel and
 * @p dst_stride the distance in *pixels* between two row starts.  Use
 * BLT_FRAME_A_BASE / BLT_FRAME_B_BASE / BLT_ASSET_BASE to build them.
 *
 * Rejected before a single register write (so a bad call is harmless):
 *   BLT_ERR_UNSUPPORTED the driver is not initialised, or CAPS does not
 *                       advertise hardware fill
 *   BLT_ERR_ZERO_DIM    width or height is zero
 *   BLT_ERR_STRIDE      dst_stride < width
 *   BLT_ERR_ALIGNMENT   dst_addr is not 2-byte aligned
 *   BLT_ERR_RANGE       the rectangle leaves its FRAME_A, FRAME_B or asset
 *                       slot (cross-slot rectangles are rejected up front)
 *   BLT_ERR_BUSY        a previous task is still running
 *
 * Once the task is launched:
 *   BLT_OK              STATUS reported DONE
 *   BLT_ERR_TIMEOUT     @p max_polls expired first; the task may still run
 *   BLT_ERR_GEOMETRY, BLT_ERR_ALIGNMENT, BLT_ERR_RANGE, BLT_ERR_OVERLAP,
 *   BLT_ERR_UNSUPPORTED, BLT_ERR_BUSY, BLT_ERR_HW
 *                       STATUS reported ERROR; the code came from ERROR_CODE
 *   BLT_ERR_BUS        DDR responded with a bus error
 */
blt_result_t blt_driver_fill(uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height, uint16_t color,
                             uint32_t max_polls);

/**
 * Ask the accelerator to copy a rectangle, then wait.
 *
 * The source and destination bounding rectangles must not overlap, not even via
 * the padding between rows: the register map says an overlapping copy is always
 * refused, so this is checked here as well as in hardware.  A rectangle whose
 * end coincides with the other's start is fine.
 *
 * Fails with the same codes as blt_driver_fill(); BLT_ERR_OVERLAP is added when
 * the two bounding rectangles intersect.
 */
blt_result_t blt_driver_copy(uint32_t src_addr, uint16_t src_stride,
                             uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height,
                             uint32_t max_polls);

/**
 * Copy with a 16-bit RGB565 key: matching source pixels retain the destination.
 * Requires CAPS.COLORKEY; uses copy's geometry/range/overlap checks.
 */
blt_result_t blt_driver_colorkey(uint32_t src_addr, uint16_t src_stride,
                                uint32_t dst_addr, uint16_t dst_stride,
                                uint16_t width, uint16_t height,
                                uint16_t colorkey, uint32_t max_polls);

/**
 * Blend source and destination with global alpha (0 retains dst, 255 uses src).
 * Requires CAPS.ALPHA; source and destination must not overlap. The caller must
 * make CPU-written source and destination background visible to DMA using the
 * platform's sync operation, then invalidate readback after confirmed completion.
 */
blt_result_t blt_driver_alpha(uint32_t src_addr, uint16_t src_stride,
                             uint32_t dst_addr, uint16_t dst_stride,
                             uint16_t width, uint16_t height,
                             uint8_t alpha, uint32_t max_polls);

/** Key comparison precedes blending; both COLORKEY and ALPHA caps are required.
 * Same validation, cache ownership and timeout-not-cancellation contract.
 */
blt_result_t blt_driver_key_alpha(uint32_t src_addr, uint16_t src_stride,
                                 uint32_t dst_addr, uint16_t dst_stride,
                                 uint16_t width, uint16_t height,
                                 uint16_t colorkey, uint8_t alpha,
                                 uint32_t max_polls);

/**
 * Keep waiting for the task launched by the last command call.
 *
 * Call this after a BLT_ERR_TIMEOUT when the platform says the DDR path has
 * recovered.  It performs no register write at all, so it can never damage a
 * task that is still in flight.
 *
 * @return BLT_OK            the task finished
 *         BLT_ERR_UNSUPPORTED the driver was never initialised
 *         BLT_ERR_TIMEOUT   @p max_polls expired again
 *         the mapped hardware error when STATUS reports ERROR
 */
blt_result_t blt_driver_wait(uint32_t max_polls);

#ifdef __cplusplus
}
#endif

bool blt_driver_bound_to(const blt_mmio_t *);
uint32_t blt_driver_start_writes(void);
#endif /* BITBLT_DRIVER_H */

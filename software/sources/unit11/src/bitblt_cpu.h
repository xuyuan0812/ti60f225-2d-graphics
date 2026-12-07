/*
 * bitblt_cpu.h - A-group RGB565 CPU renderer (host testable, BSP free)
 *
 * Part of the bitbltDemo software for the Ti60F225 Sapphire SoC.
 *
 * Pixel format
 * ------------
 * RGB565, little endian, 2 bytes per pixel:
 *
 *     bit  15 14 13 12 11 | 10  9  8  7  6  5 |  4  3  2  1  0
 *          R4 R3 R2 R1 R0 | G5 G4 G3 G2 G1 G0 | B4 B3 B2 B1 B0
 *
 * Every dimension in this module is expressed in PIXELS, never in bytes:
 * `width` and `height` describe the rectangle, `stride` is the number of
 * pixels between the start of two consecutive rows of the buffer.
 *
 * Bounds contract
 * ---------------
 * The caller owns the framebuffer.  This module validates the geometry it is
 * given (see `blt_result_t`) but cannot know the real allocation size, so a
 * caller must guarantee that the rectangle really lies inside the buffer.
 *
 * No function in this file touches a register, the BSP, the DDR controller or
 * the cache.  It is plain C99 and runs both on the board and on the host.
 */

#ifndef BITBLT_CPU_H
#define BITBLT_CPU_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------ RGB565 ----- */

/*
 * Pack 8-bit R/G/B components into one RGB565 pixel.
 * The unused low bits of each component are simply dropped (no rounding).
 */
#define BLT_RGB565(r, g, b)                                                   \
    ((uint16_t)((((uint16_t)(r) & 0xF8u) << 8) |                              \
                (((uint16_t)(g) & 0xFCu) << 3) |                              \
                (((uint16_t)(b) & 0xF8u) >> 3)))

/** Bytes occupied by one RGB565 pixel. */
#define BLT_BYTES_PER_PIXEL 2u

/** One RGB565 pixel. */
typedef uint16_t blt_pixel_t;

/* ------------------------------------------------------- return codes ---- */

/**
 * Status of a BitBlt software or driver operation.
 *
 * BLT_OK is zero so that `if (rc)` is enough.  Every other value describes a
 * distinct, individually testable failure; none of them ever leaves a partial
 * result behind (a rejected CPU operation writes nothing at all).
 */
typedef enum {
    BLT_OK = 0,              /**< operation completed */
    BLT_ERR_NULL = 1,        /**< a required pointer argument was NULL */
    BLT_ERR_ZERO_DIM = 2,    /**< width or height was zero */
    BLT_ERR_STRIDE = 3,      /**< stride smaller than width */
    BLT_ERR_GEOMETRY = 4,    /**< x + width exceeds stride (row would spill) */
    BLT_ERR_OVERLAP = 5,     /**< source and destination regions overlap */
    BLT_ERR_BAD_ID = 6,      /**< driver: ID register is not BITBLT_ID_VALUE */
    BLT_ERR_UNSUPPORTED = 7, /**< driver: CAPS lacks a required capability */
    BLT_ERR_BUSY = 8,        /**< display: an accepted flip has not completed */
    BLT_ERR_DISPLAY = 9,     /**< display: hardware rejected a frame flip */

    /*
     * Command path.  These mirror the shared ERROR_CODE values the accelerator
     * publishes, so a hardware failure and a software pre-check report the same
     * thing.  Values 0..9 are frozen; new codes are only ever appended.
     */
    BLT_ERR_TIMEOUT = 10,    /**< task did not finish inside the polling budget */
    BLT_ERR_ALIGNMENT = 11,  /**< an image address is not 2-byte aligned */
    BLT_ERR_RANGE = 12,      /**< rectangle leaves the legal graphics window */
    BLT_ERR_BUS = 13,        /**< DDR DMA bus error; content may be partial */
    BLT_ERR_HW = 14          /**< hardware reported an unrecognised error */
} blt_result_t;

/**
 * Human readable name of a status code, for UART diagnostics and test output.
 * Never returns NULL.
 */
const char *blt_result_str(blt_result_t result);

/* ------------------------------------------------------- CPU renderer ---- */

/**
 * Fill an axis aligned RGB565 rectangle with a single colour.
 *
 * @param pixels  first pixel of the framebuffer (row 0, column 0)
 * @param stride  pixels per row of @p pixels (>= width)
 * @param x       first column of the rectangle
 * @param y       first row of the rectangle
 * @param width   rectangle width in pixels, must be > 0
 * @param height  rectangle height in pixels, must be > 0
 * @param color   RGB565 colour to write
 *
 * @return BLT_OK, or BLT_ERR_NULL / BLT_ERR_ZERO_DIM / BLT_ERR_STRIDE /
 *         BLT_ERR_GEOMETRY.  On any error the framebuffer is left untouched.
 */
blt_result_t blt_cpu_fill(blt_pixel_t *pixels, uint16_t stride,
                          uint16_t x, uint16_t y,
                          uint16_t width, uint16_t height,
                          blt_pixel_t color);

/**
 * Copy `width` x `height` pixels of an RGB565 source rectangle to the top left
 * corner of an RGB565 destination buffer.
 *
 * Both regions start at column 0 / row 0 of their buffer and advance by their
 * own stride, so source and destination may have different row pitches.
 *
 * Overlap rule
 * ------------
 * The v1 BitBlt accelerator has no overlap-safe copy mode, so neither has this
 * reference implementation: if the pixel ranges touched by source and
 * destination intersect, the call fails with BLT_ERR_OVERLAP and writes
 * nothing.  Regions that merely touch (source `[0,8)`, destination `[8,16)`)
 * are accepted.  Callers that need an overlapping move must split it.
 *
 * @param dst         destination framebuffer, row 0 column 0
 * @param dst_stride  pixels per destination row (>= width)
 * @param src         source framebuffer, row 0 column 0
 * @param src_stride  pixels per source row (>= width)
 * @param width       rectangle width in pixels, must be > 0
 * @param height      rectangle height in pixels, must be > 0
 *
 * @return BLT_OK, or BLT_ERR_NULL / BLT_ERR_ZERO_DIM / BLT_ERR_STRIDE /
 *         BLT_ERR_OVERLAP.  On any error both buffers are left untouched.
 */
blt_result_t blt_cpu_copy(blt_pixel_t *dst, uint16_t dst_stride,
                          const blt_pixel_t *src, uint16_t src_stride,
                          uint16_t width, uint16_t height);

/* ---------------------------------------------------------- test card ---- */

/** Width in pixels of the A-group CPU/FPGA comparison card. */
#define BLT_SCENE_WIDTH 16u

/** Height in pixels of the A-group CPU/FPGA comparison card. */
#define BLT_SCENE_HEIGHT 12u

/** Black, as produced by BLT_RGB565(0, 0, 0). */
#define BLT_COLOR_BLACK 0x0000u
/** Red, as produced by BLT_RGB565(255, 0, 0). */
#define BLT_COLOR_RED 0xF800u
/** Green, as produced by BLT_RGB565(0, 255, 0). */
#define BLT_COLOR_GREEN 0x07E0u
/** Blue, as produced by BLT_RGB565(0, 0, 255). */
#define BLT_COLOR_BLUE 0x001Fu
/** White, as produced by BLT_RGB565(255, 255, 255). */
#define BLT_COLOR_WHITE 0xFFFFu

/**
 * Reference checksum of the card rendered by blt_scene_render_cpu() into a
 * compact buffer with `stride == BLT_SCENE_WIDTH`.
 *
 * This is the known answer the board demo compares against.  It is pinned
 * independently in host_tests/test_cpu_renderer.c, and the FPGA implementation
 * must reproduce the same value for the same card.
 */
#define BLT_SCENE_CHECKSUM 0x95316A3Du

/**
 * FNV-1a 32-bit checksum over RGB565 pixel values.
 *
 * Hashing whole pixels (not bytes) keeps the value independent of the
 * endianness of the buffer, so the CPU result can be compared with a hardware
 * checksum of the same card without a byte-swap step.
 *
 * @param pixels pixel array, must not be NULL
 * @param count  number of pixels; 0 is rejected
 * @return checksum, or 0 when @p pixels is NULL or @p count is 0
 */
uint32_t blt_checksum16(const blt_pixel_t *pixels, uint32_t count);

/**
 * Render the fixed A-group comparison card into `BLT_SCENE_WIDTH` x
 * `BLT_SCENE_HEIGHT` pixels at the start of @p fb:
 *
 *     +----------------+
 *     | .RRRRRR.GGGGGG.|   black 16x12 background
 *     | .RRRRRR.GGGGGG.|   6x4 red block    at (1, 1)
 *     | .RRRRRR.GGGGGG.|   6x4 green block  at (9, 1)
 *     | .RRRRRR.GGGGGG.|   14x4 blue bar    at (1, 7)
 *     | ................|
 *     | .BBBBBBBBBBBBBB|
 *     | .BBBBBBBBBBBBBB|
 *     | .BBBBBBBBBBBBBB|
 *     | .BBBBBBBBBBBBBB|
 *     | ................|
 *     | ................|
 *     +----------------+
 *
 * The card is rendered through blt_cpu_fill(), so it is a direct CPU reference
 * for the FPGA Fill/Copy comparison and its checksum is pinned by the host
 * tests.  Only the card area is written: columns beyond @p stride - width keep
 * whatever the caller had there.
 *
 * @param fb     framebuffer, row 0 column 0
 * @param stride pixels per row, must be >= BLT_SCENE_WIDTH
 *
 * @return BLT_OK, or BLT_ERR_NULL / BLT_ERR_STRIDE.
 */
blt_result_t blt_scene_render_cpu(blt_pixel_t *fb, uint16_t stride);

#ifdef __cplusplus
}
#endif

#endif /* BITBLT_CPU_H */

/*
 * bitblt_cpu.c - A-group RGB565 CPU renderer
 *
 * Pure C99, no BSP, no MMIO, no cache maintenance.  This is both the golden
 * reference for the FPGA BitBlt accelerator and the fallback renderer used
 * before the accelerator reports Fill/Copy/display capability.
 */

#include "bitblt_cpu.h"

#include <string.h>

const char *blt_result_str(blt_result_t result)
{
    switch (result) {
    case BLT_OK:            return "BLT_OK";
    case BLT_ERR_NULL:      return "BLT_ERR_NULL";
    case BLT_ERR_ZERO_DIM:  return "BLT_ERR_ZERO_DIM";
    case BLT_ERR_STRIDE:    return "BLT_ERR_STRIDE";
    case BLT_ERR_GEOMETRY:  return "BLT_ERR_GEOMETRY";
    case BLT_ERR_OVERLAP:   return "BLT_ERR_OVERLAP";
    case BLT_ERR_BAD_ID:    return "BLT_ERR_BAD_ID";
    case BLT_ERR_UNSUPPORTED: return "BLT_ERR_UNSUPPORTED";
    case BLT_ERR_BUSY:      return "BLT_ERR_BUSY";
    case BLT_ERR_DISPLAY:   return "BLT_ERR_DISPLAY";
    case BLT_ERR_TIMEOUT:   return "BLT_ERR_TIMEOUT";
    case BLT_ERR_ALIGNMENT: return "BLT_ERR_ALIGNMENT";
    case BLT_ERR_RANGE:     return "BLT_ERR_RANGE";
    case BLT_ERR_BUS:       return "BLT_ERR_BUS";
    case BLT_ERR_HW:        return "BLT_ERR_HW";
    }
    return "BLT_ERR_UNKNOWN";
}

/*
 * Validate a rectangle description.  Deliberately separated from the drawing
 * code so that every entry point rejects bad parameters *before* it writes.
 *
 * The checks are ordered so that the most specific reason wins:
 *   - zero width/height is a dimension error,
 *   - stride < width means the row pitch cannot even describe one row,
 *   - x + width > stride means the row would run into the next row.
 */
static blt_result_t validate_rect(uint16_t stride, uint16_t x,
                                  uint16_t width, uint16_t height)
{
    if (width == 0u || height == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    if (stride < width) {
        return BLT_ERR_STRIDE;
    }
    if ((uint32_t)x + (uint32_t)width > (uint32_t)stride) {
        return BLT_ERR_GEOMETRY;
    }
    return BLT_OK;
}

blt_result_t blt_cpu_fill(blt_pixel_t *pixels, uint16_t stride,
                          uint16_t x, uint16_t y,
                          uint16_t width, uint16_t height,
                          blt_pixel_t color)
{
    blt_result_t rc;
    uint32_t row;

    if (pixels == NULL) {
        return BLT_ERR_NULL;
    }

    rc = validate_rect(stride, x, width, height);
    if (rc != BLT_OK) {
        return rc;
    }

#if defined(__riscv_flen) && __riscv_flen >= 64
    /* The FD core has a 64-bit data path. A raw double load/store preserves
       all four RGB565 pixels, including bit patterns representing NaNs.
       There is no floating arithmetic or color conversion here. */
    typedef double pixel_quad_t __attribute__((__may_alias__));
    uint32_t pair64=(uint32_t)color|((uint32_t)color<<16);
    union {uint64_t bits;double value;} quad={.bits=(uint64_t)pair64|((uint64_t)pair64<<32)};
    for(row=0;row<height;row++){
        blt_pixel_t *out=pixels+((uint32_t)y+row)*stride+x;
        uint32_t left=width;
        while(left&&((uintptr_t)out&7u)){*out++=color;--left;}
        pixel_quad_t *words=(pixel_quad_t *)(void *)out;
        while(left>=16){words[0]=quad.value;words[1]=quad.value;words[2]=quad.value;words[3]=quad.value;words+=4;left-=16;}
        while(left>=4){*words++=quad.value;left-=4;}
        out=(blt_pixel_t *)(void *)words;
        while(left--)*out++=color;
    }
    return BLT_OK;
#endif
    /* Uniform-byte RGB565 colors (especially the full-screen black clear)
       can use the C library's aligned word stores instead of halfword loops. */
    if ((uint8_t)color == (uint8_t)(color >> 8)) {
        if (width == stride &&
            (uint64_t)width * height * sizeof(*pixels) <= SIZE_MAX) {
            memset(pixels + (uint32_t)y * stride, (uint8_t)color,
                   (size_t)width * height * sizeof(*pixels));
        } else {
            for (row = 0u; row < (uint32_t)height; row++) {
                uint32_t base = ((uint32_t)y + row) * stride + x;
                memset(pixels + base, (uint8_t)color,
                       (size_t)width * sizeof(*pixels));
            }
        }
        return BLT_OK;
    }

    /* The board's 32-bit bus can store two RGB565 pixels per transaction.
       may_alias keeps these aligned word stores valid for uint16_t buffers. */
    typedef uint32_t pixel_pair_t __attribute__((__may_alias__));
    const uint32_t pair=(uint32_t)color|((uint32_t)color<<16);
    for (row = 0u; row < (uint32_t)height; row++) {
        uint32_t base = ((uint32_t)y + row) * (uint32_t)stride + (uint32_t)x;
        blt_pixel_t *out=pixels+base;
        uint32_t left=width;
        if(((uintptr_t)out&3u)&&left){*out++=color;--left;}
        pixel_pair_t *words=(pixel_pair_t *)(void *)out;
        while(left>=8){words[0]=pair;words[1]=pair;words[2]=pair;words[3]=pair;words+=4;left-=8;}
        while(left>=2){*words++=pair;left-=2;}
        if(left)*(blt_pixel_t *)(void *)words=color;
    }

    return BLT_OK;
}

/*
 * Number of bytes the rectangle touches in its buffer, measured from the first
 * pixel of the rectangle to the byte just past its last pixel.  Row padding is
 * included, which is deliberate: the v1 accelerator treats a copy as one linear
 * move per buffer, so anything between the first and last touched byte is part
 * of the region as far as safety is concerned.
 */
static uint32_t region_bytes(uint16_t stride, uint16_t width, uint16_t height)
{
    return (((uint32_t)(height - 1u) * (uint32_t)stride) + (uint32_t)width) *
           BLT_BYTES_PER_PIXEL;
}

/*
 * Reject overlapping source and destination regions.
 *
 * Both regions are half open byte ranges.  With `delta` being the destination
 * address relative to the source address, they overlap exactly when
 *     delta < source_bytes  &&  delta > -destination_bytes
 * which also covers a destination placed before the source (negative delta).
 *
 * The pointer difference is taken through intptr_t: that conversion is
 * implementation defined, not undefined, and every target we build for (rv32
 * on the board, x86-64 on the host) has a flat address space.  Comparing two
 * unrelated pointers directly would be undefined.
 */
static blt_result_t check_overlap(const blt_pixel_t *dst, uint16_t dst_stride,
                                  const blt_pixel_t *src, uint16_t src_stride,
                                  uint16_t width, uint16_t height)
{
    intptr_t delta = (intptr_t)(const void *)dst - (intptr_t)(const void *)src;
    intptr_t src_bytes = (intptr_t)region_bytes(src_stride, width, height);
    intptr_t dst_bytes = (intptr_t)region_bytes(dst_stride, width, height);

    if (delta < src_bytes && delta > -dst_bytes) {
        return BLT_ERR_OVERLAP;
    }
    return BLT_OK;
}

blt_result_t blt_cpu_copy(blt_pixel_t *dst, uint16_t dst_stride,
                          const blt_pixel_t *src, uint16_t src_stride,
                          uint16_t width, uint16_t height)
{
    blt_result_t rc;
    uint32_t row;

    if (dst == NULL || src == NULL) {
        return BLT_ERR_NULL;
    }

    /* Validate both sides before the overlap test so that a bad parameter is
       always reported as such, never as a misleading overlap error. */
    rc = validate_rect(dst_stride, 0u, width, height);
    if (rc != BLT_OK) {
        return rc;
    }
    rc = validate_rect(src_stride, 0u, width, height);
    if (rc != BLT_OK) {
        return rc;
    }

    rc = check_overlap(dst, dst_stride, src, src_stride, width, height);
    if (rc != BLT_OK) {
        return rc;
    }

    for (row = 0u; row < (uint32_t)height; row++) {
        blt_pixel_t *d = dst + (row * (uint32_t)dst_stride);
        const blt_pixel_t *s = src + (row * (uint32_t)src_stride);

        memcpy(d, s, (size_t)width * BLT_BYTES_PER_PIXEL);
    }

    return BLT_OK;
}

/* ----------------------------------------------------------- checksum ---- */

uint32_t blt_checksum16(const blt_pixel_t *pixels, uint32_t count)
{
    /* FNV-1a: offset basis 2166136261, prime 16777619, 32 bit wrap. */
    uint32_t hash = 2166136261u;
    uint32_t i;

    if (pixels == NULL || count == 0u) {
        return 0u;
    }

    for (i = 0u; i < count; i++) {
        hash ^= (uint32_t)pixels[i];
        hash *= 16777619u;
    }

    return hash;
}

/* ---------------------------------------------------------- test card ---- */

blt_result_t blt_scene_render_cpu(blt_pixel_t *fb, uint16_t stride)
{
    blt_result_t rc;

    if (fb == NULL) {
        return BLT_ERR_NULL;
    }
    if (stride < (uint16_t)BLT_SCENE_WIDTH) {
        return BLT_ERR_STRIDE;
    }

    /* Black field first: every other shape is drawn on top of it. */
    rc = blt_cpu_fill(fb, stride, 0u, 0u,
                      (uint16_t)BLT_SCENE_WIDTH, (uint16_t)BLT_SCENE_HEIGHT,
                      BLT_COLOR_BLACK);
    if (rc != BLT_OK) {
        return rc;
    }

    rc = blt_cpu_fill(fb, stride, 1u, 1u, 6u, 4u, BLT_COLOR_RED);
    if (rc != BLT_OK) {
        return rc;
    }

    rc = blt_cpu_fill(fb, stride, 9u, 1u, 6u, 4u, BLT_COLOR_GREEN);
    if (rc != BLT_OK) {
        return rc;
    }

    rc = blt_cpu_fill(fb, stride, 1u, 7u, 14u, 4u, BLT_COLOR_BLUE);
    if (rc != BLT_OK) {
        return rc;
    }

    return BLT_OK;
}

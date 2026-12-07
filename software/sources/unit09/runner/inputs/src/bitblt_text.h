/* Minimal backend-neutral 5x7 text used by the on-screen FPS overlay. */
#ifndef BITBLT_TEXT_H
#define BITBLT_TEXT_H

#include <stdint.h>

#include "bitblt_demo.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BLT_TEXT_GLYPH_WIDTH 5u
#define BLT_TEXT_GLYPH_HEIGHT 7u
#define BLT_TEXT_GLYPH_ADVANCE 6u

/*
 * Draw the small FPS alphabet, including RENDER/PRESENT/LOAD/UNMEASURED.
 * Horizontal runs are coalesced, so each run becomes one backend Fill call.
 */
blt_result_t blt_text_draw(const blt_demo_backend_t *backend,
                           uint32_t frame_addr, uint16_t stride,
                           uint16_t x, uint16_t y, const char *text,
                           uint16_t color, uint8_t scale,
                           uint32_t max_polls);

#ifdef __cplusplus
}
#endif

#endif /* BITBLT_TEXT_H */

/* Deterministic, backend-neutral workload for CPU/BitBlt FPS comparison. */
#ifndef BITBLT_DEMO_H
#define BITBLT_DEMO_H

#include <stdint.h>

#include "bitblt_cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BLT_DEMO_MAX_SPRITES 256u
#define BLT_DEMO_SPRITE_WIDTH 16u
#define BLT_DEMO_SPRITE_HEIGHT 16u
#define BLT_DEMO_ASSET_COUNT 4u

typedef enum {
    BLT_DEMO_FILL = 1,
    BLT_DEMO_COPY = 2
} blt_demo_command_type_t;

/* A normalized command record used by tests and tracing tools. */
typedef struct {
    blt_demo_command_type_t type;
    uint32_t src_addr;
    uint32_t dst_addr;
    uint16_t src_stride;
    uint16_t dst_stride;
    uint16_t width;
    uint16_t height;
    uint16_t color;
} blt_demo_command_t;

typedef struct {
    uint16_t x;
    uint16_t y;
    int16_t vx;
    int16_t vy;
    uint8_t asset_index;
} blt_demo_sprite_t;

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t sprite_count;
    uint32_t frame_number;
    blt_demo_sprite_t sprites[BLT_DEMO_MAX_SPRITES];
} blt_demo_scene_t;

typedef blt_result_t (*blt_demo_fill_fn)(void *ctx, uint32_t dst_addr,
                                         uint16_t dst_stride,
                                         uint16_t width, uint16_t height,
                                         uint16_t color,
                                         uint32_t max_polls);

typedef blt_result_t (*blt_demo_copy_fn)(void *ctx, uint32_t src_addr,
                                         uint16_t src_stride,
                                         uint32_t dst_addr,
                                         uint16_t dst_stride,
                                         uint16_t width, uint16_t height,
                                         uint32_t max_polls);

typedef struct {
    blt_demo_fill_fn fill;
    blt_demo_copy_fn copy;
    void *ctx;
} blt_demo_backend_t;

/* Build a reproducible set of moving sprites for one comparison run. */
blt_result_t blt_demo_scene_init(blt_demo_scene_t *scene,
                                 uint16_t width, uint16_t height,
                                 uint16_t sprite_count, uint32_t seed);

/* Clear a frame and copy every sprite through the selected backend. */
blt_result_t blt_demo_render(const blt_demo_scene_t *scene,
                             const blt_demo_backend_t *backend,
                             uint32_t frame_addr, uint32_t asset_base,
                             uint32_t max_polls);

/* Advance exactly one frame, reflecting sprites at all four frame edges. */
void blt_demo_scene_advance(blt_demo_scene_t *scene);

#ifdef __cplusplus
}
#endif

#endif /* BITBLT_DEMO_H */

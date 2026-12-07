#include "bitblt_demo.h"

#include <stddef.h>
#include <stdint.h>

#define BLT_DEMO_ASSET_BYTES                                                \
    ((uint32_t)BLT_DEMO_SPRITE_WIDTH * BLT_DEMO_SPRITE_HEIGHT *            \
     BLT_BYTES_PER_PIXEL)

static uint32_t blt_demo_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static int16_t blt_demo_velocity(uint32_t value)
{
    int16_t speed = (int16_t)(1u + (value % 3u));

    return (value & UINT32_C(0x100)) != 0u ? (int16_t)-speed : speed;
}

blt_result_t blt_demo_scene_init(blt_demo_scene_t *scene,
                                 uint16_t width, uint16_t height,
                                 uint16_t sprite_count, uint32_t seed)
{
    uint32_t state = seed;
    uint16_t i;
    uint32_t x_positions;
    uint32_t y_positions;

    if (scene == NULL) {
        return BLT_ERR_NULL;
    }
    if (width == 0u || height == 0u || sprite_count == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    if (width < BLT_DEMO_SPRITE_WIDTH ||
        height < BLT_DEMO_SPRITE_HEIGHT ||
        sprite_count > BLT_DEMO_MAX_SPRITES) {
        return BLT_ERR_GEOMETRY;
    }

    scene->width = width;
    scene->height = height;
    scene->sprite_count = sprite_count;
    scene->frame_number = 0u;
    x_positions = (uint32_t)width - BLT_DEMO_SPRITE_WIDTH + 1u;
    y_positions = (uint32_t)height - BLT_DEMO_SPRITE_HEIGHT + 1u;

    for (i = 0u; i < sprite_count; ++i) {
        blt_demo_sprite_t *sprite = &scene->sprites[i];

        sprite->x = (uint16_t)(blt_demo_random(&state) % x_positions);
        sprite->y = (uint16_t)(blt_demo_random(&state) % y_positions);
        sprite->vx = blt_demo_velocity(blt_demo_random(&state));
        sprite->vy = blt_demo_velocity(blt_demo_random(&state));
        sprite->asset_index =
            (uint8_t)(blt_demo_random(&state) % BLT_DEMO_ASSET_COUNT);
    }

    return BLT_OK;
}

blt_result_t blt_demo_render(const blt_demo_scene_t *scene,
                             const blt_demo_backend_t *backend,
                             uint32_t frame_addr, uint32_t asset_base,
                             uint32_t max_polls)
{
    blt_result_t result;
    uint16_t i;

    if (scene == NULL || backend == NULL || backend->fill == NULL ||
        backend->copy == NULL) {
        return BLT_ERR_NULL;
    }

    result = backend->fill(backend->ctx, frame_addr, scene->width,
                           scene->width, scene->height, BLT_COLOR_BLACK,
                           max_polls);
    if (result != BLT_OK) {
        return result;
    }

    for (i = 0u; i < scene->sprite_count; ++i) {
        const blt_demo_sprite_t *sprite = &scene->sprites[i];
        uint64_t dst_offset;
        uint64_t src_offset;
        uint64_t dst_addr;
        uint64_t src_addr;

        if ((uint32_t)sprite->x + BLT_DEMO_SPRITE_WIDTH > scene->width ||
            (uint32_t)sprite->y + BLT_DEMO_SPRITE_HEIGHT > scene->height ||
            sprite->asset_index >= BLT_DEMO_ASSET_COUNT) {
            return BLT_ERR_GEOMETRY;
        }

        dst_offset = ((uint64_t)sprite->y * scene->width + sprite->x) *
                     BLT_BYTES_PER_PIXEL;
        src_offset = (uint64_t)sprite->asset_index * BLT_DEMO_ASSET_BYTES;
        dst_addr = (uint64_t)frame_addr + dst_offset;
        src_addr = (uint64_t)asset_base + src_offset;
        if (dst_addr > UINT32_MAX || src_addr > UINT32_MAX) {
            return BLT_ERR_RANGE;
        }

        result = backend->copy(backend->ctx, (uint32_t)src_addr,
                               BLT_DEMO_SPRITE_WIDTH, (uint32_t)dst_addr,
                               scene->width, BLT_DEMO_SPRITE_WIDTH,
                               BLT_DEMO_SPRITE_HEIGHT, max_polls);
        if (result != BLT_OK) {
            return result;
        }
    }

    return BLT_OK;
}

static void blt_demo_advance_axis(uint16_t *position, int16_t *velocity,
                                  uint16_t limit)
{
    int32_t next = (int32_t)*position + *velocity;

    if (next < 0) {
        next = -next;
        *velocity = (int16_t)-*velocity;
    } else if ((uint32_t)next > limit) {
        next = (int32_t)limit - (next - (int32_t)limit);
        *velocity = (int16_t)-*velocity;
    }
    *position = (uint16_t)next;
}

void blt_demo_scene_advance(blt_demo_scene_t *scene)
{
    uint16_t i;
    uint16_t max_x;
    uint16_t max_y;

    if (scene == NULL || scene->width < BLT_DEMO_SPRITE_WIDTH ||
        scene->height < BLT_DEMO_SPRITE_HEIGHT) {
        return;
    }

    max_x = (uint16_t)(scene->width - BLT_DEMO_SPRITE_WIDTH);
    max_y = (uint16_t)(scene->height - BLT_DEMO_SPRITE_HEIGHT);
    for (i = 0u; i < scene->sprite_count; ++i) {
        blt_demo_advance_axis(&scene->sprites[i].x, &scene->sprites[i].vx,
                              max_x);
        blt_demo_advance_axis(&scene->sprites[i].y, &scene->sprites[i].vy,
                              max_y);
    }
    scene->frame_number++;
}

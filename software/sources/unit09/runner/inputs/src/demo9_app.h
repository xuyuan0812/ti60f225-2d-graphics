#ifndef DEMO9_APP_H
#define DEMO9_APP_H

#include "demo9_display.h"
#include "bitblt_demo_backends.h"
#include "bitblt_text.h"

#define DEMO9_ASSET_BASE UINT32_C(0x01197000)
#define DEMO9_ASSET_BYTES 2048u
#define DEMO9_TIMER_HZ UINT64_C(100000000)
#define DEMO9_APP_SEED UINT32_C(0x20261016)
#define DEMO9_OVERLAY_ROWS 3u
#define DEMO9_OVERLAY_CHARS 64u

typedef enum { DEMO9_CPU = 0, DEMO9_HW = 1 } demo9_mode_t;
typedef struct {
    uint64_t render_ticks, window_ticks;
    uint32_t frames, render_fps, present_fps;
    bool valid;
} demo9_result_t;
typedef struct {
    demo9_result_t load[4][2];
} demo9_results_t;
typedef struct {
    demo9_display_t *display;
    uint32_t frame;
    blt_demo_cpu_backend_t cpu_map;
    blt_demo_backend_t cpu, hardware;
    char overlay[DEMO9_OVERLAY_ROWS][DEMO9_OVERLAY_CHARS];
} demo9_app_t;

int demo9_load_index(uint32_t sprites);
blt_result_t demo9_result_save(demo9_results_t *results, uint32_t sprites,
                               demo9_mode_t mode, uint32_t frames,
                               uint64_t render_ticks, uint64_t window_ticks);
uint16_t demo9_asset_pixel(uint32_t asset, uint32_t x, uint32_t y);
blt_result_t demo9_app_init(demo9_app_t *app, demo9_display_t *display,
                            blt_pixel_t *frame_a, blt_pixel_t *frame_b,
                            blt_pixel_t *assets);
blt_result_t demo9_app_render(demo9_app_t *app, const blt_demo_scene_t *scene,
                              demo9_mode_t mode, uint64_t *elapsed);
blt_result_t demo9_app_overlay(demo9_app_t *app, uint32_t sprites,
                               demo9_mode_t mode, const demo9_results_t *results);

#endif

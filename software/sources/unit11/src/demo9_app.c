/* Formal A scene/text with the board-verified display and completion paths. */
#include "demo9_app.h"
#include <stdio.h>
#include <string.h>

int demo9_load_index(uint32_t sprites)
{ return sprites == 32 ? 0 : sprites == 64 ? 1 : sprites == 128 ? 2 : sprites == 256 ? 3 : -1; }

blt_result_t demo9_result_save(demo9_results_t *results, uint32_t sprites,
                               demo9_mode_t mode, uint32_t frames,
                               uint64_t render_ticks, uint64_t window_ticks)
{
    int index = demo9_load_index(sprites);
    demo9_result_t *r;
    if (!results) return BLT_ERR_NULL;
    if (index < 0 || mode > DEMO9_HW || (int)mode < 0) return BLT_ERR_GEOMETRY;
    if (!frames || !render_ticks || !window_ticks || render_ticks > window_ticks)
        return BLT_ERR_GEOMETRY;
    r = &results->load[index][mode];
    r->frames = frames; r->render_ticks = render_ticks; r->window_ticks = window_ticks;
    r->render_fps = (uint32_t)((uint64_t)frames * DEMO9_TIMER_HZ / render_ticks);
    r->present_fps = (uint32_t)((uint64_t)frames * DEMO9_TIMER_HZ / window_ticks);
    r->valid = true;
    return BLT_OK;
}

uint16_t demo9_asset_pixel(uint32_t asset, uint32_t x, uint32_t y)
{
    static const uint16_t colors[4] = {0xf800u, 0x07e0u, 0x001fu, 0xffe0u};
    if (x == 0 || y == 0 || x == 15 || y == 15) return 0xffffu;
    return (uint16_t)(colors[asset & 3u] ^ ((x & 3u) << 5) ^ (y & 3u));
}

/* Basic mode has the same CPU clear in both paths; only sprite drawing is
 * offloaded. This flag also retains the original full-device comparison. */
__attribute__((section(".data"))) volatile uint32_t app_basic_cpu_clear=1;

static bool destination(demo9_app_t *app, uint32_t address, uint16_t stride,
                         uint16_t width, uint16_t height)
{
    uint32_t pixels;
    if (!width || !height || stride != DEMO9_WIDTH || (address & 1u) || address < app->frame)
        return false;
    pixels = (address - app->frame)/2u;
    return pixels < DEMO9_WIDTH*DEMO9_HEIGHT &&
        pixels % DEMO9_WIDTH + width <= DEMO9_WIDTH &&
        pixels / DEMO9_WIDTH + height <= DEMO9_HEIGHT;
}

static blt_result_t hardware_fill(void *ctx, uint32_t dst, uint16_t stride,
                                   uint16_t width, uint16_t height,
                                   uint16_t color, uint32_t polls)
{
    demo9_app_t *app = ctx;
    uint64_t start = demo9_ticks();
    blt_result_t rc;
    (void)polls;
    if (!destination(app,dst,stride,width,height)) return BLT_ERR_RANGE;
    rc = demo9_frame_begin(app->display,app->frame);
    if (rc != BLT_OK) return rc;
    demo9_to_device();
    return demo9_finish_task(app->display,
        blt_driver_fill(dst,stride,width,height,color,1),start);
}

static blt_result_t hardware_copy(void *ctx, uint32_t src, uint16_t src_stride,
                                   uint32_t dst, uint16_t dst_stride,
                                   uint16_t width, uint16_t height, uint32_t polls)
{
    demo9_app_t *app = ctx;
    uint64_t end;
    uint64_t start = demo9_ticks();
    blt_result_t rc;
    (void)polls;
    if (!destination(app,dst,dst_stride,width,height) || !width || !height ||
        src_stride < width || src < DEMO9_ASSET_BASE || (src & 1u)) return BLT_ERR_RANGE;
    end = (uint64_t)src + 2u*((uint64_t)(height-1u)*src_stride + width);
    if (end > DEMO9_ASSET_BASE+DEMO9_ASSET_BYTES) return BLT_ERR_RANGE;
    rc = demo9_frame_begin(app->display,app->frame);
    if (rc != BLT_OK) return rc;
    demo9_to_device();
    return demo9_finish_task(app->display,
        blt_driver_copy(src,src_stride,dst,dst_stride,width,height,1),start);
}

blt_result_t demo9_app_init(demo9_app_t *app, demo9_display_t *display,
                            blt_pixel_t *frame_a, blt_pixel_t *frame_b,
                            blt_pixel_t *assets)
{
    blt_demo_cpu_region_t regions[] = {
        {DEMO9_FRAME_A,frame_a,DEMO9_WIDTH*DEMO9_HEIGHT},
        {DEMO9_FRAME_B,frame_b,DEMO9_WIDTH*DEMO9_HEIGHT},
        {DEMO9_ASSET_BASE,assets,DEMO9_ASSET_BYTES/2u}
    };
    blt_result_t rc;
    if (!app || !display) return BLT_ERR_NULL;
    memset(app,0,sizeof *app);
    app->display = display;
    rc = blt_demo_cpu_backend_init(&app->cpu_map,regions,3,&app->cpu);
    if (rc != BLT_OK) return rc;
    app->hardware.fill=hardware_fill; app->hardware.copy=hardware_copy;
    app->hardware.ctx=app;
    return BLT_OK;
}

/* The four immutable reference textures contain no 0xf81f pixels. The native
 * identity sampler therefore copies them exactly while reusing its four-slot
 * texture cache, rather than rereading every sprite row through generic COPY.
 * The original immediate backend remains available without a native queue. */
volatile uint32_t app_basic_queue_trial=1,app_basic_queue_frames,app_basic_queue_jobs;
volatile uint32_t app_basic_cached_frames;
#pragma GCC push_options
#pragma GCC optimize ("Os")
static const blt_demo_affine_t basic_copy_identity={{65536,0,0,0,65536,0},16,16};
typedef struct {demo9_app_t *app;const blt_demo_backend_t *queue;bool cached;} BasicQueue;
static blt_result_t basic_queue_fill(void *ctx,uint32_t dst,uint16_t stride,
    uint16_t width,uint16_t height,uint16_t color,uint32_t polls)
{
    BasicQueue *q=ctx;
    /* No sprite or prefix has been submitted before this first scene fill. */
    if(app_basic_cpu_clear)
        return q->app->cpu.fill(q->app->cpu.ctx,dst,stride,width,height,color,polls);
    return q->queue->fill(q->queue->ctx,dst,stride,width,height,color,polls);
}
static blt_result_t basic_queue_copy(void *ctx,uint32_t src,uint16_t src_stride,
    uint32_t dst,uint16_t dst_stride,uint16_t width,uint16_t height,uint32_t polls)
{
    BasicQueue *q=ctx;(void)polls;
    uint64_t end=(uint64_t)src+2u*((uint64_t)(height?height-1u:0u)*src_stride+width);
    if(!destination(q->app,dst,dst_stride,width,height)||src_stride<width||
       src<DEMO9_ASSET_BASE||(src&1u)||end>DEMO9_ASSET_BASE+DEMO9_ASSET_BYTES)
        return BLT_ERR_RANGE;
    blt_pixel_t *pixels;blt_result_t rc=blt_demo_cpu_map_rect(&q->app->cpu,
        src,src_stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    if(q->cached&&src_stride==16&&width==16&&height==16&&
       (src-DEMO9_ASSET_BASE)%512u==0)
        return blt_demo_queue_affine(q->queue,dst,dst_stride,pixels,&basic_copy_identity,0);
    return blt_demo_queue_copy_stable(q->queue,dst,dst_stride,pixels,src_stride,width,height);
}
__attribute__((noinline)) blt_result_t demo9_app_render(demo9_app_t *app, const blt_demo_scene_t *scene,
                              demo9_mode_t mode, uint64_t *elapsed)
{
    uint64_t start;
    blt_result_t rc;
    if (!app || !scene || !elapsed) return BLT_ERR_NULL;
    if (scene->width != DEMO9_WIDTH || scene->height != DEMO9_HEIGHT ||
        demo9_load_index(scene->sprite_count) < 0 || mode > DEMO9_HW || (int)mode < 0)
        return BLT_ERR_GEOMETRY;
    app->frame = app->display->buffers.back_addr;
    start = demo9_ticks();
    rc = demo9_frame_begin(app->display,app->frame);
    if (rc != BLT_OK) return rc;
    demo9_from_device();
    const blt_demo_backend_t *backend=mode==DEMO9_CPU?&app->cpu:&app->hardware;
    BasicQueue q={app,NULL,false};
    blt_demo_backend_t queued={basic_queue_fill,basic_queue_copy,&q};
    bool batching=mode==DEMO9_HW&&app_basic_queue_trial&&
        blt_demo_queue_enabled();
    if(batching){
        rc=blt_demo_queue_begin(&app->cpu,app->frame,&q.queue);
        if(rc!=BLT_OK)return rc;
        q.cached=blt_demo_queue_affine_backend(q.queue);
        backend=&queued;
    }
    rc = blt_demo_render(scene,backend,app->frame,DEMO9_ASSET_BASE,1);
    if(batching){
        blt_result_t finished=blt_demo_queue_finish(false);
        if(finished!=BLT_OK)rc=finished;
        demo9_from_device(); /* One completed list before cached CPU OSD reads. */
        if(rc==BLT_OK){++app_basic_queue_frames;app_basic_queue_jobs+=scene->sprite_count+1u;
            if(q.cached)++app_basic_cached_frames;}
    }
    demo9_to_device();
    *elapsed = demo9_ticks()-start;
    return rc;
}
#pragma GCC pop_options

blt_result_t demo9_app_overlay(demo9_app_t *app, uint32_t sprites,
                               demo9_mode_t mode, const demo9_results_t *results)
{
    uint32_t m;
    int index = demo9_load_index(sprites);
    blt_result_t rc;
    if (!app || !results) return BLT_ERR_NULL;
    if (index < 0 || mode > DEMO9_HW || (int)mode < 0) return BLT_ERR_GEOMETRY;
    rc = demo9_frame_begin(app->display,app->frame);
    if (rc != BLT_OK) return rc;
    rc = app->cpu.fill(app->cpu.ctx,app->frame,DEMO9_WIDTH,DEMO9_WIDTH,72,0,1);
    if (rc != BLT_OK) return rc;
    (void)snprintf(app->overlay[0],DEMO9_OVERLAY_CHARS,"%s LOAD %u FPS",
                   mode == DEMO9_CPU ? "CPU" : "HW",(unsigned)sprites);
    for (m=0; m<2; m++) {
        const demo9_result_t *r = &results->load[index][m];
        char render[16]="UNMEASURED", present[16]="UNMEASURED";
        if (r->valid) {
            (void)snprintf(render,sizeof render,"%u",(unsigned)r->render_fps);
            (void)snprintf(present,sizeof present,"%u",(unsigned)r->present_fps);
        }
        (void)snprintf(app->overlay[m+1],DEMO9_OVERLAY_CHARS,
            "%s RENDER: %s PRESENT: %s",m == DEMO9_CPU ? "CPU":"HW",render,present);
    }
    for (m=0; m<DEMO9_OVERLAY_ROWS; m++) {
        rc = blt_text_draw(&app->cpu,app->frame,DEMO9_WIDTH,8,(uint16_t)(8+20*m),
                            app->overlay[m],0xffffu,2,1);
        if (rc != BLT_OK) return rc;
    }
    demo9_to_device();
    return BLT_OK;
}

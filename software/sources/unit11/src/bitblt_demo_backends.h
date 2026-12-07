/* CPU-memory and hardware-driver adapters for the shared demo command stream. */
#ifndef BITBLT_DEMO_BACKENDS_H
#define BITBLT_DEMO_BACKENDS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "bitblt_demo.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BLT_DEMO_CPU_MAX_REGIONS 4u

typedef struct {
    uint32_t base_addr;
    blt_pixel_t *pixels;
    uint32_t pixel_count;
} blt_demo_cpu_region_t;

typedef struct {
    blt_demo_cpu_region_t regions[BLT_DEMO_CPU_MAX_REGIONS];
    uint16_t region_count;
} blt_demo_cpu_backend_t;

#ifdef BLT_DEMO_CPU_METRICS
/* Host test counters only; never enabled in target image. */
typedef struct {
    uint64_t resolves, fill_calls, fill_pixels, keyed_calls, keyed_pixels;
    uint64_t overlay_calls, overlay_pixels;
} blt_demo_cpu_metrics_t;
extern blt_demo_cpu_metrics_t blt_demo_cpu_metrics;
#endif

/* Bind CPU-visible framebuffer/asset regions to the generic demo callbacks. */
blt_result_t blt_demo_cpu_backend_init(
    blt_demo_cpu_backend_t *cpu, const blt_demo_cpu_region_t *regions,
    uint16_t region_count, blt_demo_backend_t *backend);

/* Resolve one CPU drawing span. Only the exact unwrapped CPU backend is
 * accepted. Caller retains buffer ownership/fences and writes within the span. */
blt_result_t blt_demo_cpu_map_rect(const blt_demo_backend_t *,uint32_t,uint16_t,
    uint16_t,uint16_t,blt_pixel_t **);
/* Optional foreground damage observer for the exact CPU backend. NULL sink
 * unbinds it. Observer records bounds only and must not reenter the renderer. */
typedef void (*blt_demo_damage_sink_t)(void *,uint32_t,uint16_t,uint16_t,uint16_t);
blt_result_t blt_demo_cpu_damage_sink(const blt_demo_backend_t *,blt_demo_damage_sink_t,void *);

/* Optional bulk CPU path. Only recognizes the unwrapped backend installed by
 * blt_demo_cpu_backend_init; UNSUPPORTED means no writes and caller may use
 * generic callbacks. Source is caller-owned readable immutable RGB565 storage
 * of src_width*src_height pixels. Caller retains frame ownership/fence duties.
 * All destination resolution and geometry/overlap checks precede any write. */
/* Exact opaque spans for stable key pixels, generated once by the owner.
 * offset[y]..offset[y+1] contains byte pairs [first,end), width/height<=64. */
typedef struct {const blt_pixel_t *phase[4];uint16_t offset[65];uint8_t spans[];} blt_demo_keyed_runs_t;
/* Reserve this many bytes for a descriptor generated from width/height. */
#define BLT_DEMO_KEYED_RUN_BYTES(w,h) ((offsetof(blt_demo_keyed_runs_t,spans)+((size_t)(w)+1u)/2u*2u*(h)+7u)&~(size_t)7u)
/* Four immutable pixel copies with each possible RGB565 alignment modulo8. */
#define BLT_DEMO_KEYED_PACKED_BYTES(w,h) ((BLT_DEMO_KEYED_RUN_BYTES(w,h)+14u+4u*((size_t)(w)*(h)*2u+16u))&~(size_t)7u)
blt_result_t blt_demo_keyed_packed_init(blt_demo_keyed_runs_t *,
    const blt_pixel_t *,uint16_t,uint16_t,blt_pixel_t);
blt_result_t blt_demo_keyed_runs_init(blt_demo_keyed_runs_t *,
    const blt_pixel_t *,uint16_t,uint16_t,blt_pixel_t);
blt_result_t blt_demo_cpu_keyed_sprite_runs(const blt_demo_backend_t *,
    uint32_t,uint16_t,const blt_pixel_t *,uint16_t,uint16_t,uint16_t,uint16_t,
    uint16_t,uint16_t,blt_pixel_t,const blt_demo_keyed_runs_t *);
blt_result_t blt_demo_cpu_keyed_sprite(const blt_demo_backend_t *backend,
    uint32_t dst_addr, uint16_t dst_stride,
    const blt_pixel_t *src, uint16_t src_width, uint16_t src_height,
    uint16_t src_x, uint16_t src_y, uint16_t width, uint16_t height,
    blt_pixel_t key);

/* Ordered, synchronous command-list transport. A successful submit has completed
 * every job and made device writes CPU-visible. Failure poisons this queue: an
 * uncertain DMA source/destination must never be reused. sources[] retains full
 * host pointers for an independent software device used by pixel tests. */
typedef struct {uint32_t word[16];} blt_demo_job_t;
typedef blt_result_t (*blt_demo_queue_submit_t)(void *,const blt_demo_job_t *,
    const blt_pixel_t *const *,unsigned,bool);
blt_result_t blt_demo_queue_configure(blt_demo_queue_submit_t,void *);
/* Optional start returns with the supplied prefix still device-owned. Wait
 * must confirm completion before any descriptor/model/source reuse. A failure
 * poisons the queue, including its retained prefix arenas. Startup-only flag. */
typedef blt_result_t (*blt_demo_queue_wait_t)(void *,bool);
blt_result_t blt_demo_queue_configure_async(blt_demo_queue_submit_t,blt_demo_queue_wait_t);
extern volatile uint32_t blt_queue_async_prefix_enabled;
extern volatile uint32_t blt_queue_async_prefix_admitted;
/* CLINT100MHz: mode2 keeps an estimated10ms logic budget, reserving the
 * remaining refresh interval for CPU preparation/fences. This is admission,
 * never a sleep, FPS limit or permission to skip debt. Latch before capture. */
static inline bool blt_demo_queue_prefix_admit(uint32_t mode,uint32_t logic_ticks)
{return mode==1u||(mode==2u&&logic_ticks&&logic_ticks<=UINT32_C(1000000));}
extern volatile uint32_t blt_queue_async_prefixes,blt_queue_async_waits;
bool blt_demo_queue_enabled(void);
blt_result_t blt_demo_queue_copy_stable(const blt_demo_backend_t *,uint32_t,uint16_t,const blt_pixel_t *,uint16_t,uint16_t,uint16_t);
/* Read-only ownership gate, in addition to physical device completion. */
bool blt_demo_queue_quiescent(void);
bool blt_demo_queue_backend(const blt_demo_backend_t *);
/* Nonzero identifies currently pending source reads. Changes after every
 * successful flush and begin; zero means this backend has no pending reads. */
uint64_t blt_demo_queue_source_epoch(const blt_demo_backend_t *);
typedef struct {int32_t q[6];uint16_t width,height;} blt_demo_affine_t;
typedef struct {blt_demo_affine_t affine;uint32_t reserved;} blt_demo_model_geometry_t;
/* Immutable aligned32B geometry, retained until the enclosing submit completes.
 * The native descriptor is exactly16B; full host pointers stay in the logical
 * shadow when an independent software device executes the same queue. */
typedef struct {float x,y;const blt_pixel_t *source;const blt_demo_model_geometry_t *geometry;} blt_demo_model_t;
blt_result_t blt_demo_queue_enable_model(bool);
bool blt_demo_queue_model_backend(const blt_demo_backend_t *);
blt_result_t blt_demo_queue_model(const blt_demo_backend_t *,uint32_t,
    const blt_pixel_t *,const blt_demo_model_geometry_t *,float,float);
/* Borrow unpublished positions for one immutable source/geometry pair. Fill
 * x/y in at most capacity records; commit fills their source/geometry. No
 * intervening queue operation is permitted before commit; commit consumes the
 * borrow even for zero records. A flush invalidates every outstanding borrow. */
typedef struct {
    blt_demo_model_t *items;
    const blt_pixel_t *source;
    const blt_demo_model_geometry_t *geometry;
    unsigned first,capacity,jobs;
    uint64_t epoch;
} blt_demo_model_span_t;
blt_result_t blt_demo_queue_model_span(const blt_demo_backend_t *,uint32_t,
    const blt_pixel_t *,const blt_demo_model_geometry_t *,blt_demo_model_span_t *);
blt_result_t blt_demo_queue_model_commit(blt_demo_model_span_t *,unsigned);
/* Mixed ROM-owner capture. Each item must use one of the validated immutable
 * sources and an aligned32B geometry inside the validated owned allocation.
 * Caller fills all four descriptor fields, preserves order, and commits before
 * any other queue operation or geometry overwrite. */
blt_result_t blt_demo_queue_model_mixed_span(const blt_demo_backend_t *,uint32_t,
    const blt_pixel_t *const *,unsigned,const blt_demo_model_geometry_t *,size_t,
    blt_demo_model_span_t *);
blt_result_t blt_demo_queue_model_mixed_commit(blt_demo_model_span_t *,unsigned);
extern volatile uint32_t blt_queue_model_instances;
extern volatile uint32_t blt_queue_span_instances,blt_queue_span_commits;
struct LaserRasterGeometry;
struct LaserRasterPoint;
blt_result_t blt_demo_queue_enable_laser(bool);
blt_result_t blt_demo_queue_enable_laser_mask(bool);
blt_result_t blt_demo_queue_enable_laser_vertices(bool);
bool blt_demo_queue_laser_vertices_backend(const blt_demo_backend_t *);
bool blt_demo_queue_laser_vertices_enabled(void);
blt_result_t blt_demo_queue_laser_vertices(const blt_demo_backend_t *,uint32_t,
    const struct LaserRasterPoint *,blt_pixel_t);
bool blt_demo_queue_laser_backend(const blt_demo_backend_t *);
bool blt_demo_queue_laser_mask_backend(const blt_demo_backend_t *);
bool blt_demo_queue_laser_mask_enabled(void);
blt_result_t blt_demo_queue_laser(const blt_demo_backend_t *,uint32_t,
    const struct LaserRasterGeometry *,blt_pixel_t);
/* Read-only transport view; valid only while submit owns the immutable arena. */
blt_result_t blt_demo_queue_laser_pending(const struct LaserRasterGeometry **,unsigned *);
extern volatile uint32_t blt_queue_laser_instances;
blt_result_t blt_demo_queue_enable_affine(bool);
bool blt_demo_queue_affine_backend(const blt_demo_backend_t *);
/* Immutable16x16 source; q order is a,b,c,d,e,f. Destination is already clipped.
 * Source/version remains immutable within a list; a new list drops textures. */
blt_result_t blt_demo_queue_affine(const blt_demo_backend_t *,uint32_t,uint16_t,
    const blt_pixel_t *,const blt_demo_affine_t *,uint32_t);
/* Integer crop of an immutable transform. Checked origin arithmetic preserves
 * its cached coefficients; no expanded transform copy is required. */
blt_result_t blt_demo_queue_affine_clipped(const blt_demo_backend_t *,uint32_t,uint16_t,
    const blt_pixel_t *,const blt_demo_affine_t *,uint16_t,uint16_t,uint16_t,uint16_t,uint32_t);
blt_result_t blt_demo_queue_begin(const blt_demo_backend_t *,uint32_t,
    const blt_demo_backend_t **);
blt_result_t blt_demo_queue_finish(bool);
blt_result_t blt_demo_queue_source_barrier(const blt_demo_backend_t *,const void *,size_t);
blt_result_t blt_demo_queue_sprite(const blt_demo_backend_t *,uint32_t,uint16_t,
    const blt_pixel_t *,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,
    blt_pixel_t,bool);
extern volatile uint32_t blt_queue_jobs,blt_queue_lists,blt_queue_prefix_flushes;
extern volatile uint32_t blt_queue_affine_jobs;

/* PROPOSED: exact unwrapped CPU only; no writes for unsupported/invalid/alias.
 * Each nonNULL layer is src_width*src_height*4 readable immutable RGBA bytes;
 * NULL skips that layer. Caller owns frame/fences and clips viewport.
 * Expand destination565 once, paste layer0 thenlayer1 in RGB888, quantize once.
 * This contract is NOT equality to an unquantized whole-scene RGB framebuffer. */
/* Quiescent startup selection only, after platform read-alias qualification.
 * Pixel stores remain ordinary write-through; only overlay background reads
 * use the uncached CPU data alias. Host pointers keep their usual semantics. */
void blt_demo_cpu_frame_reads_uncached(bool);
blt_result_t blt_demo_cpu_overlay2(const blt_demo_backend_t *,uint32_t,uint16_t,
    const uint8_t *,const uint8_t *,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t);

/* Bind the generic callbacks to blt_driver_fill()/blt_driver_copy(). */
void blt_demo_hardware_backend_init(blt_demo_backend_t *backend);


/* Ordered global RGB565 Alpha commands; source bytes remain owned until drain. */
blt_result_t blt_demo_queue_alpha(const blt_demo_backend_t *,uint32_t,uint16_t,
    const blt_pixel_t *,uint16_t,uint16_t,uint16_t,blt_pixel_t,uint8_t,bool);
blt_result_t blt_demo_queue_drain(const blt_demo_backend_t *);
blt_result_t blt_demo_cpu_resolve_write(blt_demo_cpu_backend_t *,uint32_t,uint16_t,
    uint16_t,uint16_t,blt_pixel_t **);
extern volatile uint32_t blt_queue_alpha_jobs,blt_queue_alpha_done;

#ifdef __cplusplus
}
#endif

#endif /* BITBLT_DEMO_BACKENDS_H */

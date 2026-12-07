#ifndef DEMO9_DISPLAY_H
#define DEMO9_DISPLAY_H

#include "bitblt_double_buffer.h"

#define DEMO9_FRAME_A UINT32_C(0x01100040)
#define DEMO9_FRAME_B UINT32_C(0x01900040)
#define DEMO9_WIDTH 640u
#define DEMO9_HEIGHT 480u

typedef struct {
    blt_double_buffer_t buffers;
    bool frozen;
} demo9_display_t;

/* Supplied by demo9_soc.c, or the small host test's fake clock/MMIO. */
uint64_t demo9_ticks(void);
bool demo9_ddr_ready(void);
void demo9_to_device(void);
void demo9_from_device(void);

/* Zero-initialize once. A frozen instance cannot be reopened or reused. */
blt_result_t demo9_display_open(demo9_display_t *d, const blt_mmio_t *mmio);
blt_result_t demo9_display_present(demo9_display_t *d);
/* Foreground-only service while a completed back buffer awaits its flip.
 * Callback must never draw, present, reconfigure, or change buffer ownership. */
typedef void (*demo9_present_service_t)(void *);
blt_result_t demo9_display_set_present_service(demo9_display_t *,demo9_present_service_t,void *);
/* Optional foreground polling gate, sharing the service context. It may accrue
 * clock debt but never dispatch UI, draw, present, or change buffer ownership. */
typedef bool (*demo9_present_ready_t)(void *);
blt_result_t demo9_display_set_present_ready(demo9_display_t *,demo9_present_ready_t);
/* Optional foreground phase observer for completion/flip waits. It records
 * timestamps only and cannot dispatch work or change device ownership. */
typedef unsigned (*demo9_wait_begin_t)(uint64_t);
typedef void (*demo9_wait_end_t)(unsigned,uint64_t);
blt_result_t demo9_display_set_wait_observer(demo9_display_t *,demo9_wait_begin_t,demo9_wait_end_t);
blt_result_t demo9_display_close(demo9_display_t *d);
blt_result_t demo9_fill(demo9_display_t *d, uint32_t address, uint16_t color);
blt_result_t demo9_copy_marker(demo9_display_t *d, uint32_t address);

/* Scene backends use the same ownership check and timed completion path. */
blt_result_t demo9_frame_begin(demo9_display_t *d, uint32_t address);
blt_result_t demo9_finish_task(demo9_display_t *d, blt_result_t rc,
                              uint64_t start);

#endif

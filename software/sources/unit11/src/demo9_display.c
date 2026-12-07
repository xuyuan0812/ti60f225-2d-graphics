#include "schedule_trace.h"
/* Ti60F225 stage-2 adapter for pinned A driver/double-buffer code.
 * No cancellation or automatic recovery: uncertain ownership stays frozen.
 */
#include "demo9_display.h"

#define TIMEOUT_TICKS UINT64_C(200000000) /* BSP CLINT: 100 MHz, two seconds. */
#define MAX_POLLS 1000000u             /* Also bound a stopped timer. */

volatile uint64_t demo9_perf_present_ticks;
volatile uint32_t demo9_perf_present_calls, demo9_perf_last_present_ticks;
volatile uint64_t demo9_perf_present_service_ticks;
static demo9_display_t *service_display;
static demo9_present_service_t present_service;
static demo9_present_ready_t present_ready;
static void *present_service_context;
static demo9_display_t *wait_display;
static demo9_wait_begin_t wait_begin;
static demo9_wait_end_t wait_end;
blt_result_t demo9_display_set_wait_observer(demo9_display_t *d,demo9_wait_begin_t begin,demo9_wait_end_t end)
{
    if(!begin&&!end){wait_display=NULL;wait_begin=NULL;wait_end=NULL;return BLT_OK;}
    if(!d||!begin||!end)return BLT_ERR_NULL;
    if(d->frozen||!d->buffers.initialized||d->buffers.flip_pending)return BLT_ERR_BUSY;
    if(wait_display&&wait_display!=d)return BLT_ERR_BUSY;
    wait_display=d;wait_begin=begin;wait_end=end;return BLT_OK;
}
static unsigned wait_phase_begin(demo9_display_t *d)
{return wait_display==d&&wait_begin?wait_begin(demo9_ticks()):0;}
static void wait_phase_end(demo9_display_t *d,unsigned previous)
{if(wait_display==d&&wait_end)wait_end(previous,demo9_ticks());}
blt_result_t demo9_display_set_present_service(demo9_display_t *d,
    demo9_present_service_t service,void *context)
{
    if(!service){service_display=NULL;present_service=NULL;present_ready=NULL;present_service_context=NULL;return BLT_OK;}
    if(!d)return BLT_ERR_NULL;
    if(d->frozen||!d->buffers.initialized||d->buffers.flip_pending)return BLT_ERR_BUSY;
    service_display=d;present_service=service;present_ready=NULL;present_service_context=context;return BLT_OK;
}
blt_result_t demo9_display_set_present_ready(demo9_display_t *d,demo9_present_ready_t ready)
{
    if(!ready){present_ready=NULL;return BLT_OK;}
    if(!d||d!=service_display||!present_service)return BLT_ERR_NULL;
    if(d->frozen||!d->buffers.initialized||d->buffers.flip_pending)return BLT_ERR_BUSY;
    present_ready=ready;return BLT_OK;
}

static uint32_t rd(demo9_display_t *d, uint32_t offset)
{ return d->buffers.mmio.read(d->buffers.mmio.ctx, offset); }
static void wr(demo9_display_t *d, uint32_t offset, uint32_t value)
{ d->buffers.mmio.write(d->buffers.mmio.ctx, offset, value); }
static blt_result_t freeze(demo9_display_t *d, blt_result_t rc)
{ d->frozen = true; return rc; }
static bool fault(demo9_display_t *d)
{
    return !demo9_ddr_ready() ||
        (rd(d, BLT_REG_DISP_STATUS) & (BLT_DISP_ERROR | BLT_DISP_UNDERFLOW)) ||
        rd(d, BLT_REG_DISP_ERROR_CODE) != 0;
}
static bool expired(uint64_t start, uint32_t polls)
{ return polls == MAX_POLLS || demo9_ticks() - start >= TIMEOUT_TICKS; }

blt_result_t demo9_display_open(demo9_display_t *d, const blt_mmio_t *mmio)
{
    uint32_t count, status, polls;
    uint64_t start;
    blt_result_t rc;
    if (d == NULL || mmio == NULL || mmio->read == NULL || mmio->write == NULL)
        return BLT_ERR_NULL;
    if (d->frozen || d->buffers.initialized) return BLT_ERR_BUSY;
    rc = blt_driver_init(mmio);
    if (rc != BLT_OK) return rc; /* Identity/capability checks never write. */
    d->buffers.mmio = *mmio;
    status = rd(d, BLT_REG_DISP_STATUS);
    if (fault(d) || rd(d, BLT_REG_DISP_CTRL) != 0 ||
        (status & (BLT_DISP_ENABLED | BLT_DISP_PENDING)) ||
        (rd(d, BLT_REG_STATUS) & (BLT_STATUS_BUSY | BLT_STATUS_ERROR)) ||
        rd(d, BLT_REG_ERROR_CODE) != 0) return BLT_ERR_BUSY;

    count = rd(d, BLT_REG_DISP_FLIP_COUNT);
    wr(d, BLT_REG_DISP_SIZE, blt_pack_u16(DEMO9_WIDTH, DEMO9_HEIGHT));
    wr(d, BLT_REG_DISP_STRIDE, DEMO9_WIDTH);
    wr(d, BLT_REG_DISP_STATUS, BLT_DISP_FLIP_DONE);
    wr(d, BLT_REG_DISP_NEXT_ADDR, DEMO9_FRAME_A);
    demo9_to_device();
    wr(d, BLT_REG_DISP_FLIP, BLT_DISP_FLIP_REQUEST);
    start = demo9_ticks();
    for (polls = 0; ; polls++) {
        status = rd(d, BLT_REG_DISP_STATUS);
        if (fault(d)) return freeze(d, BLT_ERR_DISPLAY);
        if (!(status & BLT_DISP_PENDING) && (status & BLT_DISP_ACTIVE_VALID) &&
            rd(d, BLT_REG_DISP_ACTIVE_ADDR) == DEMO9_FRAME_A &&
            rd(d, BLT_REG_DISP_FLIP_COUNT) == count + 1u) break;
        if (expired(start, polls)) return freeze(d, BLT_ERR_TIMEOUT);
    }
    wr(d, BLT_REG_DISP_STATUS, BLT_DISP_FLIP_DONE);
    rc = blt_double_buffer_init(&d->buffers, mmio, blt_driver_caps(),
                                DEMO9_FRAME_A, DEMO9_FRAME_B);
    if (rc != BLT_OK) return freeze(d, rc);
    wr(d, BLT_REG_DISP_CTRL, BLT_DISP_ENABLE);
    start = demo9_ticks();
    for (polls = 0; ; polls++) {
        if (fault(d)) return freeze(d, BLT_ERR_DISPLAY);
        if ((rd(d, BLT_REG_DISP_STATUS) &
             (BLT_DISP_ENABLED | BLT_DISP_ACTIVE_VALID | BLT_DISP_PENDING)) ==
             (BLT_DISP_ENABLED | BLT_DISP_ACTIVE_VALID)) return BLT_OK;
        if (expired(start, polls)) return freeze(d, BLT_ERR_TIMEOUT);
    }
}

static blt_result_t present_wait(demo9_display_t *d,uint32_t count,uint64_t perf_start,uint64_t start)
{
    uint64_t serviced=0;
    uint32_t polls,status;
    blt_result_t rc;
    for (polls = 0; ; polls++) {
        if (fault(d)) return freeze(d, BLT_ERR_DISPLAY);
        status = rd(d, BLT_REG_DISP_STATUS);
        if ((status & (BLT_DISP_PENDING | BLT_DISP_FLIP_DONE)) == BLT_DISP_FLIP_DONE &&
            rd(d, BLT_REG_DISP_ACTIVE_ADDR) == d->buffers.pending_addr &&
            rd(d, BLT_REG_DISP_FLIP_COUNT) != count + 1u)
            return freeze(d, BLT_ERR_DISPLAY);
        /* The patched A poll retains pending and ownership on any error. */
        rc = blt_double_buffer_poll_flip(&d->buffers);
        if (rc == BLT_OK) {
            if (rd(d, BLT_REG_DISP_FLIP_COUNT) != count + 1u || fault(d))
                return freeze(d, BLT_ERR_DISPLAY);
            demo9_perf_last_present_ticks=(uint32_t)(demo9_ticks()-perf_start-serviced);
            demo9_perf_present_ticks+=demo9_perf_last_present_ticks;
            ++demo9_perf_present_calls;
            SCT_EVENT(SCT_FLIP_DONE,rd(d,BLT_REG_DISP_FRAME_COUNT),count+1u,
                rd(d,BLT_REG_DISP_STATUS),d->buffers.front_addr);
            return BLT_OK;
        }
        if (rc != BLT_ERR_BUSY) return freeze(d, rc);
        if (expired(start, polls)) return freeze(d, BLT_ERR_TIMEOUT);
        if(service_display==d&&present_service&&(!present_ready||present_ready(present_service_context))){
            uint64_t before=demo9_ticks();
            SCT_EVENT(SCT_FLIP_SERVE,status,rd(d,BLT_REG_DISP_FRAME_COUNT),count,0);
            present_service(present_service_context);
            uint64_t elapsed=demo9_ticks()-before;
            serviced+=elapsed;demo9_perf_present_service_ticks+=elapsed;
        }
    }
}

blt_result_t demo9_display_present(demo9_display_t *d)
{
    uint64_t perf_start=demo9_ticks();
    if (d->frozen || !d->buffers.initialized || d->buffers.flip_pending)
        return BLT_ERR_BUSY;
    uint32_t status = rd(d, BLT_REG_DISP_STATUS);
    if (fault(d) || (status & (BLT_DISP_ENABLED | BLT_DISP_ACTIVE_VALID |
                              BLT_DISP_PENDING)) !=
                              (BLT_DISP_ENABLED | BLT_DISP_ACTIVE_VALID) ||
        rd(d, BLT_REG_DISP_ACTIVE_ADDR) != d->buffers.front_addr ||
        (rd(d, BLT_REG_STATUS) & (BLT_STATUS_BUSY | BLT_STATUS_ERROR)))
        return freeze(d, BLT_ERR_DISPLAY);
    uint32_t count = rd(d, BLT_REG_DISP_FLIP_COUNT);
    demo9_to_device();
    blt_result_t rc = blt_double_buffer_request_flip(&d->buffers);
    if (rc != BLT_OK) return freeze(d, rc);
    uint64_t start = demo9_ticks();
    unsigned trace_previous=schedule_trace_phase;schedule_trace_phase=SCT_FLIP_PHASE;
    SCT_EVENT(SCT_FLIP_REQUEST,rd(d,BLT_REG_DISP_FRAME_COUNT),count,rd(d,BLT_REG_DISP_STATUS),d->buffers.pending_addr);
    unsigned previous=wait_phase_begin(d);
    rc=present_wait(d,count,perf_start,start);
    wait_phase_end(d,previous);
    schedule_trace_phase=trace_previous;
    return rc;
}

blt_result_t demo9_display_close(demo9_display_t *d)
{
    uint32_t polls;
    uint64_t start = demo9_ticks();
    /* A failed present is not a cancellation: no stop write while pending. */
    if (d->frozen || d->buffers.flip_pending) return BLT_ERR_BUSY;
    if (rd(d, BLT_REG_DISP_STATUS) & BLT_DISP_PENDING) return BLT_ERR_BUSY;
    if (rd(d, BLT_REG_STATUS) & BLT_STATUS_BUSY) return BLT_ERR_BUSY;
    if (rd(d, BLT_REG_DISP_CTRL) != 0) wr(d, BLT_REG_DISP_CTRL, 0);
    for (polls = 0; ; polls++) {
        if (fault(d)) return freeze(d, BLT_ERR_DISPLAY);
        if (!(rd(d, BLT_REG_DISP_STATUS) &
              (BLT_DISP_ENABLED | BLT_DISP_PENDING))) {
            d->buffers.initialized = false;
            if(service_display==d)
                demo9_display_set_present_service(NULL,NULL,NULL);
            if(wait_display==d)demo9_display_set_wait_observer(NULL,NULL,NULL);
            return BLT_OK;
        }
        if (expired(start, polls)) return freeze(d, BLT_ERR_TIMEOUT);
    }
}

static blt_result_t task_done_wait(demo9_display_t *d, blt_result_t rc, uint64_t start)
{
    uint32_t polls = 0;
    while (rc == BLT_ERR_TIMEOUT) {
        if (fault(d)) return freeze(d, BLT_ERR_DISPLAY);
        if (expired(start, polls++)) return freeze(d, BLT_ERR_TIMEOUT);
        rc = blt_driver_wait(1);
    }
    if (rc != BLT_OK) return freeze(d, rc);
    if (rd(d, BLT_REG_STATUS) != BLT_STATUS_DONE ||
        rd(d, BLT_REG_ERROR_CODE) != 0 || fault(d))
        return freeze(d, BLT_ERR_HW);
    demo9_from_device();
    return BLT_OK;
}
static blt_result_t task_done(demo9_display_t *d,blt_result_t rc,uint64_t start)
{
    unsigned previous=wait_phase_begin(d);
    rc=task_done_wait(d,rc,start);
    wait_phase_end(d,previous);
    return rc;
}

static bool writable(demo9_display_t *d, uint32_t address)
{
    if (d->frozen || d->buffers.flip_pending) return false;
    if (address != DEMO9_FRAME_A && address != DEMO9_FRAME_B) return false;
    if (fault(d) || (rd(d, BLT_REG_DISP_STATUS) & BLT_DISP_PENDING)) {
        d->frozen = true;
        return false;
    }
    if (rd(d, BLT_REG_DISP_STATUS) & BLT_DISP_ENABLED) {
        if (!d->buffers.initialized ||
            rd(d, BLT_REG_DISP_ACTIVE_ADDR) != d->buffers.front_addr) {
            d->frozen = true;
            return false;
        }
        return address == d->buffers.back_addr;
    }
    return rd(d, BLT_REG_DISP_CTRL) == 0;
}

blt_result_t demo9_frame_begin(demo9_display_t *d, uint32_t address)
{
    if (!writable(d, address)) return BLT_ERR_BUSY;
    if (rd(d, BLT_REG_STATUS) & (BLT_STATUS_BUSY | BLT_STATUS_ERROR))
        return freeze(d, BLT_ERR_BUSY);
    return BLT_OK;
}

blt_result_t demo9_finish_task(demo9_display_t *d, blt_result_t rc,
                              uint64_t start)
{ return task_done(d, rc, start); }

blt_result_t demo9_fill(demo9_display_t *d, uint32_t address, uint16_t color)
{
    uint64_t start = demo9_ticks();
    if (!writable(d, address)) return BLT_ERR_BUSY;
    demo9_to_device();
    return task_done(d, blt_driver_fill(address, DEMO9_WIDTH, DEMO9_WIDTH,
                                       DEMO9_HEIGHT, color, 1), start);
}

blt_result_t demo9_copy_marker(demo9_display_t *d, uint32_t address)
{
    uint64_t start = demo9_ticks();
    if (!writable(d, address)) return BLT_ERR_BUSY;
    demo9_to_device();
    /* Vertically separate bounding rectangles, as required by the A driver. */
    return task_done(d, blt_driver_copy(address + 2u*(16u*DEMO9_WIDTH+32u),
        DEMO9_WIDTH, address + 2u*(64u*DEMO9_WIDTH+32u), DEMO9_WIDTH,
        16, 16, 1), start);
}

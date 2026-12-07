#include "game_cadence.h"
#include "board_profile_capabilities.h"
#include "blt_offset_policy.h"
_Static_assert(DPAD_BOARD_HAS_EXTERNAL_USER_IRQ == 0 &&
               DPAD_BOARD_HAS_AXI_A_DEVICE == 0 &&
               DPAD_BOARD_HAS_PHYSICAL_I2C == 0, "NO_EXTERNAL_IO profile required");
_Static_assert(BLT_BASE == UINT32_C(0xf8100100), "review BLT mapping");
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
#include "target_game_accounted.h"
#include "title_clint_clock.h"
volatile uint32_t title_account_result,title_account_steps;
#endif
/* Autonomous CPU/HW application in dedicated DDR regions.
 * The on-chip bootloader waits for DDR before loading this program.
 * The ISR never draws or changes mode. No debugger release is required. */
#include "demo9_app.h"
#include "demo9_key_timer.h"
#include "controller_target.h"
#include "target_game.h"
#include "target_game_render.h"
#include "target_game_combined.h"
#include "../unit11/src/schedule_trace.h"
#include "target_focus_platform.h"
#include <stdlib.h>
/* Last result from selecting the global Alpha backend. */
volatile blt_result_t app_focus_status;

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define PIXEL(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define REGION_BYTES 622592u

volatile uint32_t cflm_image_identity=UINT32_C(0x43464c4d);
volatile uint32_t app_magic, app_close_arm;
volatile uint32_t app_stage, app_fail, app_pending, app_ready, app_closed, app_terminal;
volatile uint32_t app_mode = DEMO9_HW, app_sprites = 64, app_seed = DEMO9_APP_SEED;
volatile uint32_t app_presents, app_switches, app_last_keys, app_irq_count;
volatile uint32_t app_catchup_batches;
/* CLINT measurements: logical service and render/present are separate costs. */
volatile uint64_t app_perf_logic_ticks, app_perf_render_present_ticks, app_perf_window_ticks;
volatile uint64_t app_perf_wall_steps_discarded;
volatile uint32_t app_perf_steps, app_perf_batches;
volatile uint32_t app_perf_last_logic_ticks, app_perf_last_render_present_ticks;
/* Developer benchmark mailbox, serviced only at a foreground frame boundary. */
volatile uint32_t app_bench_request, app_bench_result;
volatile uint32_t app_clear_requested; /* Debug comparison; CPU is the default. */
extern int target_game_benchmark_start_main(void);
extern int target_game_benchmark_prepare(unsigned steps);
extern volatile uint32_t target_bench_mode,target_bench_lastword,target_bench_replay_length;
/* Nonzero cookie keeps the disabled diagnostic request in initialized data.
 * A DDR-only loader may set it before startup; production boot has enabled=0. */
volatile uint32_t app_bench_boot_config[7]={UINT32_C(0x42544631),0,0,0,0,0,0};
extern volatile uint32_t game_cadence_debt_limit;
volatile uint32_t app_bench_prepare_stage;
extern volatile uint32_t target_bench_replay_position,target_bench_replay_error;
extern volatile uint32_t target_bench_level_state[13];
volatile uint32_t app_rng_selftest_hash,app_rng_selftest_result;
extern volatile uint64_t demo9_perf_present_ticks;
typedef struct {uint64_t ticks,logic,render,present;uint32_t frames,steps,max_logic,max_render,ui,stage,tick,active;} AppPerfSample;
#include "perf_partition.h"
extern volatile uint64_t target_rotation_build_ticks,target_rotation_barrier_ticks;
extern volatile uint32_t target_rotation_cache_hits,target_rotation_cache_misses;
#include "present_deadline.h"
#include "../unit11/src/target_live_perf.h"
volatile uint64_t app_perf_last_present_ticks,app_perf_max_present_gap;
extern volatile uint64_t target_render_profile_ticks[10];
extern volatile uint32_t target_render_profile_calls;
static uint32_t perf_max_logic,perf_max_render;
static void perf_sample(void){}
/* Full uninterrupted diagnostic run. Disabled in the ordinary application.
 * Storage is allocated before opening the game clock and is never recycled.
 * Samples count completed flips, including repeated scan intervals as gaps. */
volatile uint32_t app_rendered_steps;
static uint32_t history_render_replay,history_render_ui,history_render_stage,history_render_tick,history_render_active;
typedef struct { AppPerfSample perf; uint64_t phase[16]; } AppHistorySample;
#define APP_HISTORY_CAPACITY 4096u
volatile AppHistorySample *app_history;
volatile uint32_t app_history_state,app_history_count,app_history_frames;
volatile uint64_t app_history_start,app_history_end,app_history_max_gap;
volatile uint64_t app_history_discarded;
volatile uint32_t app_history_replay_error;
static uint64_t history_last_present,history_last_sample;
static uint32_t history_max_logic,history_max_render;
static int history_allocate(void)
{
    if(app_bench_boot_config[0]!=UINT32_C(0x42544631)||app_bench_boot_config[1]!=1)return 1;
    app_history=calloc(APP_HISTORY_CAPACITY,sizeof(AppHistorySample));
    if(!app_history){app_history_state=3;return 0;}
    return 1;
}
static void history_open(uint64_t now)
{
    if(!app_history)return;
    app_history_start=history_last_present=history_last_sample=now;
    app_history_state=1;
}
static void history_present(void)
{
    uint64_t now=demo9_ticks();
    app_perf_note_present(&app_perf_last_present_ticks,&app_perf_max_present_gap,now);
    if(app_history_state!=1)return;
    uint64_t gap=now-history_last_present;
    history_last_present=now;++app_history_frames;
    if(gap>app_history_max_gap)app_history_max_gap=gap;
    if(app_perf_last_render_present_ticks>history_max_render)history_max_render=app_perf_last_render_present_ticks;
    /* The completed frame owns the captured input position. Logic may already
       have advanced again during its final GPU/flip wait; that must not extend
       a bounded input trace with an arbitrary neutral-input tail. */
    bool final=history_render_replay>=target_bench_replay_length||
        (target_bench_level_state[8]&&target_bench_level_state[6]);
    if(now-history_last_sample<UINT64_C(100000000)&&!final)return;
    unsigned slot=app_history_count;
    if(slot>=APP_HISTORY_CAPACITY){app_history_state=3;return;}
    AppHistorySample value={0};
    value.perf=(AppPerfSample){now,app_perf_logic_ticks,app_perf_render_present_ticks,demo9_perf_present_ticks,
        app_presents,app_perf_steps,history_max_logic,history_max_render,history_render_ui,
        history_render_stage,history_render_tick,history_render_active};
    value.phase[0]=now;value.phase[1]=target_render_profile_calls;
    for(unsigned i=0;i<8;i++)value.phase[i+2]=target_render_profile_ticks[i];
    value.phase[10]=target_rotation_build_ticks;value.phase[11]=target_rotation_barrier_ticks;
    value.phase[12]=target_rotation_cache_hits;value.phase[13]=target_rotation_cache_misses;
    value.phase[14]=blt_queue_prefix_flushes;value.phase[15]=blt_queue_jobs;
    app_history[slot]=value;app_history_count=slot+1;
    history_last_sample=now;history_max_logic=history_max_render=0;
    app_history_end=now;app_history_discarded=app_perf_wall_steps_discarded;
    app_history_replay_error=target_bench_replay_error;
    if(final)app_history_state=2;
}
volatile uint32_t app_guards_ok, app_assets_ok, app_assets_hash;
volatile uint32_t app_display_status, app_display_error, app_draw_status;
volatile uint32_t app_mcause, app_mepc, app_mtval;
volatile blt_result_t app_rc;
demo9_keys_t app_keys;
demo9_controls_t app_controls;
demo9_results_t app_results;
static demo9_display_t display;
static demo9_app_t application;
static TargetGameCombined combined;
static TargetGameClearPolicy clear_policy=CFLG_CLEAR_POLICY;
static const TargetGameAdvPolicy advanced_policy=CFLG_PLAYER_POLICY;
static uint32_t stage_guard_hash;
volatile uint32_t app_advanced_enabled;
volatile uint32_t app_clear_enabled;
static uint32_t guard_a, guard_b;
static bool timer_started;
volatile uint32_t app_clear_selftest_stage, app_clear_selftest_result;
/* Sample the interrupted instruction using the existing key timer. Stops
 * recording on terminal failure, preserving the last live hot path. */
/* Retain the latest 1.024 s in the existing bounded diagnostic heap. */
#define APP_PC_SAMPLE_CAPACITY 1024u
_Static_assert((APP_PC_SAMPLE_CAPACITY&(APP_PC_SAMPLE_CAPACITY-1u))==0,"PC ring must be a power of two");
volatile uint32_t app_pc_sample_count,app_pc_game_state;
volatile uint32_t * volatile app_pc_samples;
volatile const uint32_t app_pc_sample_capacity=APP_PC_SAMPLE_CAPACITY;
volatile uint8_t * volatile app_pc_phases;
volatile uint32_t app_pc_record_ticks[2]={0,UINT32_MAX};
volatile uint32_t app_pc_current_tick;
volatile uint32_t app_present_logic_steps;
volatile blt_result_t app_present_service_failure;
extern volatile uint64_t demo9_perf_present_service_ticks;

__attribute__((naked,noinline,noreturn)) void app_hold(void)
{ __asm__ volatile(".global app_done_spin\napp_done_spin:\nj app_done_spin"); }
extern void trap_entry(void);

void trap(void)
{
    uint32_t cause;
    __asm__ volatile("csrr %0, mcause" : "=r"(cause));
    if (cause == UINT32_C(0x80000007)) {

        demo9_key_timer_interrupt();
        app_irq_count++;
        return;
    }
    if (controller_target_fixup(cause)) return;
    app_mcause = cause;
    __asm__ volatile("csrr %0, mepc" : "=r"(app_mepc));
    __asm__ volatile("csrr %0, mtval" : "=r"(app_mtval));
    __asm__ volatile("csrwi mie, 0\ncsrci mstatus, 8" ::: "memory");
    app_fail = 7; app_terminal = 1;
    demo9_to_device(); app_hold();
}

/* A bad offset must not be converted to a plausible read value. No recovery
 * or peripheral-quiescence claim: accepted earlier work can remain active. */
volatile uint32_t app_mmio_rejected_offset;
__attribute__((noreturn,noinline)) static void mmio_offset_failstop(uint32_t offset)
{
    __asm__ volatile("csrwi mie, 0\ncsrci mstatus, 8" ::: "memory");
    app_mmio_rejected_offset = offset;
    app_fail = 8; app_terminal = 1;
    demo9_to_device();
    app_hold();
}

static uint32_t mmio_read(void *ctx, uint32_t offset)
{
    uint32_t value; (void)ctx;
    if (!storage_blt_offset_allowed(offset)) mmio_offset_failstop(offset);
    demo9_to_device(); value = REG(BITBLT_BASE + offset); demo9_to_device();
    return value;
}
volatile uint32_t app_hw_task_submissions;
static uint32_t app_live_path,app_live_path_session;
static void mmio_write(void *ctx, uint32_t offset, uint32_t value)
{
    (void)ctx;
    if (!storage_blt_offset_allowed(offset)) mmio_offset_failstop(offset);
    demo9_to_device(); REG(BITBLT_BASE + offset) = value; demo9_to_device();
    if(offset==BLT_REG_CTRL&&(value&BLT_CTRL_START))++app_hw_task_submissions;
}

static uint32_t region_hash(uint32_t start, bool guards_only)
{
    uint32_t i, hash = 2166136261u;
    for (i = 0; i < REGION_BYTES / 2u; i++) {
        /* Skip only indices the original guards-only predicate never reads. */
        if (guards_only && i == 32u && 32u + DEMO9_WIDTH*DEMO9_HEIGHT < REGION_BYTES / 2u)
            i += DEMO9_WIDTH*DEMO9_HEIGHT;
        uint32_t address = start + 2u*i;
        uint16_t value;
        if (guards_only && ((i >= 32u && i < 32u + DEMO9_WIDTH*DEMO9_HEIGHT) ||
            (address >= DEMO9_ASSET_BASE && address < DEMO9_ASSET_BASE + DEMO9_ASSET_BYTES)))
            continue;
        value = PIXEL(address);
        hash = (hash ^ (value & 255u)) * 16777619u;
        hash = (hash ^ (value >> 8)) * 16777619u;
    }
    return hash;
}
static uint32_t stage_guards(void)
{
 uint32_t h=2166136261u;
 for(unsigned i=0;i<32;i++){h=(h^PIXEL(CFLG_STAGE_GUARD_BEGIN+2u*i))*16777619u;h=(h^PIXEL(TARGET_GAME_ADV_STAGE+TARGET_GAME_ADV_BYTES+2u*i))*16777619u;}
 return h;
}
static bool intact(void)
{
    demo9_from_device();
    app_guards_ok = guard_a == region_hash(DEMO9_FRAME_A - 64u, true) &&
                    guard_b == region_hash(DEMO9_FRAME_B - 64u, true);
    app_assets_ok = app_assets_hash == blt_checksum16(
        (const blt_pixel_t *)(uintptr_t)DEMO9_ASSET_BASE, DEMO9_ASSET_BYTES / 2u);
    /* Global Alpha has its own DDR arena; only advanced.player owns this stage. */
    return app_guards_ok && app_assets_ok && (!combined.advanced.enabled || stage_guard_hash==stage_guards());
}

static uint16_t clear_test_pixel(uint32_t i,uint16_t seed)
{return (uint16_t)((i*257u)^(i>>7)^seed);}
/* Qualify the two pinned frame spans on this boot before selecting DMA clears.
 * CPU writes are not cleaned here: the Copy readback also tests warm-cache
 * visibility. Both directions and the surrounding guards must match. */
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_frame_clears(void)
{
    const uint32_t count=DEMO9_WIDTH*DEMO9_HEIGHT;
    const uint32_t addresses[2]={DEMO9_FRAME_A,DEMO9_FRAME_B};
    const uint16_t colors[2]={0x1357u,0x2468u};
    blt_result_t rc;
    app_clear_selftest_stage=1;
    for(unsigned side=0;side<2;side++){
        rc=demo9_fill(&display,addresses[side],colors[side]);
        if(rc!=BLT_OK)return rc;
    }
    demo9_from_device();
    for(uint32_t i=0;i<count;i++)
        if(PIXEL(addresses[0]+2*i)!=colors[0]||PIXEL(addresses[1]+2*i)!=colors[1])return BLT_ERR_HW;
#if defined(__riscv_flen) && __riscv_flen >= 64
    const uint16_t cpu_colors[]={0,0xffff,0x7ff0,0x7ff8,0x8000,0x12ab};
    for(unsigned side=0;side<2;side++)for(unsigned c=0;c<6;c++){
        rc=blt_cpu_fill((blt_pixel_t *)(uintptr_t)addresses[side],640,1,3,37,5,cpu_colors[c]);
        if(rc!=BLT_OK)return rc;
        demo9_from_device();
        for(unsigned y=2;y<9;y++)for(unsigned x=0;x<40;x++){
            uint16_t expected=(y>=3&&y<8&&x>=1&&x<38)?cpu_colors[c]:colors[side];
            if(PIXEL(addresses[side]+2u*(y*640u+x))!=expected)return BLT_ERR_HW;
        }
    }
#endif
    for(unsigned side=0;side<2;side++){
        app_clear_selftest_stage=2+side;
        uint16_t seed=side?0xa55au:0x5aa5u;
        for(uint32_t i=0;i<count;i++)PIXEL(addresses[side]+2*i)=clear_test_pixel(i,seed);
        demo9_to_device();
        uint64_t start=demo9_ticks();
        rc=blt_driver_copy(addresses[side],640,addresses[1-side],640,640,480,1);
        rc=demo9_finish_task(&display,rc,start);
        if(rc!=BLT_OK)return rc;
        for(uint32_t i=0;i<count;i++){
            uint16_t expected=clear_test_pixel(i,seed);
            if(PIXEL(addresses[0]+2*i)!=expected||PIXEL(addresses[1]+2*i)!=expected)return BLT_ERR_HW;
        }
    }
    if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    if(app_clear_requested)clear_policy=(TargetGameClearPolicy){true,true,true,TARGET_CLEAR_CACHE_WRITETHROUGH_OR_UNCACHED};
    app_clear_selftest_stage=4;
    return BLT_OK;
}

#include "fault_snapshot.inc"
#include "fault_recovery.inc"
#include "queue_bench.inc"
#include "affine_bench.inc"
#include "model_bench.inc"
#include "alias_bench.inc"

static uint32_t app_live_session(void)
{
    const UiGameAdapter *a=target_game_adapter();
    return a&&(a->game||a->stress)?ui_game_session_serial:0;
}
static unsigned app_live_wait_begin(uint64_t now)
{return target_live_perf_enter(TARGET_PERF_WAIT,now);}
static uint32_t app_live_capture(uint64_t now)
{
    const UiGameAdapter *a=target_game_adapter();const Game *g=a?a->game:NULL;
    uint32_t session=app_live_session(),debt=0,phase=0;
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
    TitleAccounting account;target_game_accounted_diagnostics(&account);debt=account.cadence.debt;phase=(uint32_t)account.cadence.phase;
#endif
    uint32_t alpha=target_focus_enabled()?TARGET_PERF_ALPHA_HW:
        target_focus_trial_state==TARGET_FOCUS_REFUSED?TARGET_PERF_ALPHA_REFUSED:TARGET_PERF_ALPHA_CPU;
    uint32_t bullets=target_game_render_bullet_count(g);
    if(schedule_trace_enabled)schedule_trace_at(now,SCT_MODEL,target_bench_replay_position,bullets,debt,phase);
    target_live_perf_capture(now,session,g?g->tick:a&&a->stress?a->stress->tick:0,bullets,debt,
        session==app_live_path_session?app_live_path:TARGET_PERF_PATH_UNKNOWN,alpha);
    return session;
}
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
static TargetAccountedFrame account_logic_frame(void)
{
    uint64_t logic_start=demo9_ticks();
    unsigned live_previous=target_live_perf_enter(TARGET_PERF_LOGIC,logic_start);
    TargetAccountedFrame accounted=target_game_accounted_frame(title_clint_clock,0);
    app_perf_wall_steps_discarded=target_game_wall_steps_discarded();
    if(accounted.delivered){
        app_perf_last_logic_ticks=(uint32_t)(demo9_ticks()-logic_start);
        app_perf_logic_ticks+=app_perf_last_logic_ticks;
        if(app_perf_last_logic_ticks>perf_max_logic)perf_max_logic=app_perf_last_logic_ticks;
        if(app_perf_last_logic_ticks>history_max_logic)history_max_logic=app_perf_last_logic_ticks;
        app_perf_steps+=accounted.delivered;++app_perf_batches;
        const UiGameAdapter *profile_adapter=target_game_adapter();
        app_pc_current_tick=profile_adapter&&profile_adapter->game?profile_adapter->game->tick:profile_adapter&&profile_adapter->stress?profile_adapter->stress->tick:0;
        perf_sample();
    }
    title_account_result=(uint32_t)accounted.accounting;
    title_account_steps=accounted.delivered;
    app_pc_game_state=(uint32_t)target_game_shell()->state;
    uint64_t live_end=demo9_ticks();
    if(accounted.delivered)target_live_perf_step(live_end,app_live_session(),accounted.delivered);
    target_live_perf_leave(live_previous,live_end);
    if(accounted.delivered&&schedule_trace_active()){
        TitleAccounting snapshot;target_game_accounted_diagnostics(&snapshot);
        schedule_trace_at(logic_start,SCT_LOGIC_BEGIN,0,0,0,0);
        schedule_trace_at(live_end,SCT_LOGIC_END,(uint32_t)accounted.accounting,accounted.delivered,
            snapshot.cadence.debt,(uint32_t)snapshot.cadence.phase);
    }
    return accounted;
}
__attribute__((section(".data"))) volatile uint32_t app_wait_pipeline=1;
static uint32_t wait_logic_service_frame=UINT32_MAX;
volatile uint32_t app_wait_pipeline_foreground_steps,app_wait_pipeline_backlog_steps;
static bool app_gameplay_state(void)
{UiState s=target_game_shell()->state;return s==UI_PLAYING||s==UI_BOSS_STRESS;}
static bool present_logic_ready(void *unused)
{
    (void)unused;
    if(app_present_service_failure!=BLT_OK||!app_gameplay_state()){
        if(schedule_trace_active())schedule_trace_decision(1,0,demo9_ticks());
        return false;
    }
    uint64_t now=demo9_ticks();
    if(app_wait_pipeline){
        int pending=target_game_accounted_pending(now);
        uint32_t debt=target_game_accounted_debt();
        int fits=debt!=1u||app_catchup_fits(app_perf_last_present_ticks,now,UINT64_C(100000000),app_perf_last_logic_ticks,0);
        int admit=app_wait_pipeline_admit(pending,debt,wait_logic_service_frame==app_presents,fits);
        schedule_trace_decision(admit?4:5,(uint32_t)pending,now);return admit!=0;
    }
    if(!app_catchup_fits(app_perf_last_present_ticks,now,UINT64_C(100000000),
                         app_perf_last_logic_ticks,0)){schedule_trace_decision(2,0,now);return false;}
    int pending=target_game_accounted_pending(now);
    schedule_trace_decision(pending?4:3,(uint32_t)pending,now);
    return pending!=0;
}
static void present_logic_service(void *unused)
{
    (void)unused;
    /* All pending pixels either finished rendering or reference a captured
       immutable model. Native gameplay updates only simulation/host state. Title maintenance
       and new-game benchmark commands remain outside the queued flip. */
    if(app_present_service_failure!=BLT_OK||!app_gameplay_state())return;
    uint32_t debt=app_wait_pipeline?target_game_accounted_debt():0;
    if(app_wait_pipeline&&!app_wait_pipeline_admit(1,debt,wait_logic_service_frame==app_presents,1))return;
    TargetAccountedFrame value=account_logic_frame();
    if(app_wait_pipeline&&value.delivered){
        wait_logic_service_frame=app_presents;
        if(debt>1u)app_wait_pipeline_backlog_steps+=value.delivered;
    }
    app_present_logic_steps+=value.delivered;
    switch(value.accounting){
    case TA_IDLE:return;
    case TA_CATCHING_UP:
        if(!value.delivered)app_present_service_failure=BLT_ERR_HW;
        else ++app_catchup_batches;
        return;
    case TA_DELIVERED:
        if(!value.delivered)app_present_service_failure=BLT_ERR_HW;
        return;
    default:app_present_service_failure=BLT_ERR_TIMEOUT;
        app_record_fault(APP_FAULT_SERVICE,BLT_ERR_TIMEOUT,0,0);return;
    }
}
#endif

#include "schedule_trace.inc"
#include "native_gpu_wait.inc"
#include "laser_transport.inc"
#include "laser_mask_transport.inc"
volatile uint32_t app_queue_async_owned;
volatile uint32_t app_async_admitted_frames,app_async_deferred_frames;
static uint64_t native_queue_began;
static blt_result_t native_queue_start(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    (void)unused;(void)sources;
    if(app_queue_async_owned)return BLT_ERR_BUSY;
    blt_result_t rc=demo9_frame_begin(&display,display.buffers.back_addr);
    if(rc!=BLT_OK)return rc;
    if(!count||count>4096||((uintptr_t)jobs&63u))return BLT_ERR_GEOMETRY;
    if(mmio_read(0,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR))return BLT_ERR_BUSY;
    const LaserRasterGeometry *lasers;unsigned laser_count;
    rc=blt_demo_queue_laser_pending(&lasers,&laser_count);if(rc!=BLT_OK)return rc;
    bool needs_lasers=false;
    for(unsigned i=0;i<count;i++)if(jobs[i].word[1]==9||jobs[i].word[1]==11){needs_lasers=true;break;}
    if(laser_count&&needs_lasers){
        rc=blt_demo_queue_laser_mask_enabled()?native_laser_mask_preflight(lasers,laser_count,service):
            native_laser_preflight(lasers,laser_count,service);
        if(rc!=BLT_OK)return rc;
    }
    mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);
    mmio_write(0,BLT_REG_CMD,6);
    mmio_write(0,BLT_REG_SRC_ADDR,(uint32_t)(uintptr_t)jobs);
    mmio_write(0,BLT_REG_RECT_SIZE,UINT32_C(0x10000)|count);
    /* This transport owns the backbuffer exclusively until completion. Native
       service only updates simulation and telemetry; it cannot touch either
       framebuffer or queued immutable sources. Invalidate old device pixels
       before starting DMA, so logic serviced during the wait keeps its newly
       loaded game cache lines. The platform cache is write-through; this BSP
       operation also fences all earlier CPU source/destination writes. */
    if(app_alias_selftest_result==1)demo9_to_device();
    else demo9_from_device();
    mmio_write(0,BLT_REG_CTRL,BLT_CTRL_START);
    native_queue_began=demo9_ticks();app_queue_async_owned=1;return BLT_OK;
}
static blt_result_t native_queue_wait(void *unused,bool service)
{
    (void)unused;if(!app_queue_async_owned)return BLT_ERR_BUSY;
    blt_result_t rc=native_gpu_wait(native_queue_began,service,true);
    /* No pixel read or source reuse may pass the actual device completion. */
    if(rc==BLT_OK){demo9_to_device();app_queue_async_owned=0;}
    return rc;
}
static blt_result_t native_queue_submit(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    blt_result_t rc=native_queue_start(unused,jobs,sources,count,service);
    return rc==BLT_OK?native_queue_wait(unused,service):rc;
}

volatile uint32_t app_cpu_misa,app_fpu_selftest_stage,app_fpu_selftest_result;


#include "target_advanced_demo.h"
#include "laser_bench.inc"
#include "laser_mask_bench.inc"
#include "fpclass_bench.inc"
static blt_result_t interactive(void)
{
    blt_result_t rc;
#ifndef TARGET_TITLE_ACCOUNTING_OPT_IN
    GameCadence cadence;
#endif
    if(app_queue_selftest_result==1){
        rc=blt_demo_queue_configure(native_queue_submit,NULL);
        if(rc!=BLT_OK)return rc;
        /* Existing alias qualification proves fences suffice while cached CPU
           preparation continues; do not overlap under global invalidation. */
        if(app_alias_selftest_result==1){
            rc=blt_demo_queue_configure_async(native_queue_start,native_queue_wait);
            if(rc!=BLT_OK)return rc;
        }
        if(app_laser_selftest_result==1){rc=blt_demo_queue_enable_laser(true);if(rc!=BLT_OK)return rc;}
        if(app_laser_mask_selftest_result==1){rc=blt_demo_queue_enable_laser_mask(true);if(rc!=BLT_OK)return rc;}
        if(app_laser_vertex_selftest_result==1){rc=blt_demo_queue_enable_laser_vertices(true);if(rc!=BLT_OK)return rc;}
        if(app_affine_selftest_result==1){
            rc=blt_demo_queue_enable_affine(true);if(rc!=BLT_OK)return rc;
            if(app_model_selftest_result==1){rc=blt_demo_queue_enable_model(true);if(rc!=BLT_OK)return rc;}
        }
    }
    blt_demo_cpu_frame_reads_uncached(app_alias_selftest_result==1);
    if(app_laser_selftest_result==1||app_laser_mask_selftest_result==1)target_laser_basis_open();
    if(!ri_sincos_qualify())return BLT_ERR_HW;
    if (!target_game_start()) return BLT_ERR_HW;
    if(app_bench_boot_config[0]==UINT32_C(0x42544631)&&app_bench_boot_config[1]==1){
        app_bench_prepare_stage=1;
        target_bench_mode=app_bench_boot_config[2];
        target_bench_lastword=app_bench_boot_config[3];
        target_bench_replay_length=app_bench_boot_config[5];
        /* Diagnostic flags: bit0 invincibility, bit1 retain up to a five-minute
         * backlog. Normal boot retains the original120-step abort policy. */
        if(target_bench_mode==0&&target_bench_lastword==7&&
           (app_bench_boot_config[6]&3)==3)game_cadence_debt_limit=GAME_STEP_HZ*300u;
        if(!target_game_benchmark_prepare(app_bench_boot_config[4])){
            app_bench_prepare_stage=3;return BLT_ERR_HW;
        }
        app_bench_prepare_stage=2;app_bench_result=1;
    }
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
    if(!history_allocate())return BLT_ERR_HW;
    uint64_t title_now;
    if(!title_clint_clock(0,&title_now))return BLT_ERR_TIMEOUT;
    history_open(title_now);
    if(target_game_accounted_open(title_now)!=TA_IDLE)return BLT_ERR_HW;
#else
    game_cadence_init(&cadence,demo9_ticks());
#endif
    demo9_key_timer_start(&app_keys);
    timer_started = true;
    __asm__ volatile("csrr %0, misa":"=r"(app_cpu_misa));
#if defined(__riscv_flen) && __riscv_flen == 64
#endif
    app_stage = 100;
    uint64_t perf_start=demo9_ticks();
    if(!target_live_perf_init(perf_start,100000000u,app_live_session()))return BLT_ERR_HW;
    rc=demo9_display_set_wait_observer(&display,app_live_wait_begin,target_live_perf_leave);
    if(rc!=BLT_OK)return rc;
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
    rc=demo9_display_set_present_service(&display,present_logic_service,0);
    if(rc!=BLT_OK)return rc;
    rc=demo9_display_set_present_ready(&display,present_logic_ready);
    if(rc!=BLT_OK)return rc;
#endif
    uint32_t focus_key_consumed=app_keys.presses[0],alpha_key_consumed=app_keys.presses[1];
    uint32_t attract_key0=focus_key_consumed,attract_key1=alpha_key_consumed;
    for (;;) {
        /* Check ownership before updating. Paint one committed model; later
         * logical steps may run against captured GPU jobs or a pending flip. */
        if (display.frozen || !display.buffers.initialized || display.buffers.flip_pending)
            return BLT_ERR_BUSY;
        unsigned key_activity=app_keys.presses[0]!=attract_key0||app_keys.presses[1]!=attract_key1;
        attract_key0=app_keys.presses[0];attract_key1=app_keys.presses[1];
        target_game_foreground(demo9_ticks(),key_activity);
        rc = demo9_frame_begin(&display, display.buffers.back_addr);
        if (rc != BLT_OK) { display.frozen = true; return rc; }
        if(app_bench_request==1){
            app_bench_request=0;
            app_bench_result=(uint32_t)target_game_benchmark_start_main();
        }
        /* Board KEY0 is separate from PS2 game buttons. Consume a debounced
         * counter change once, never replay a held press on later frames. */
        uint32_t focus_key_now=app_keys.presses[0];
        if(target_game_shell()->state==UI_ALPHA_SHOWCASE)focus_key_consumed=focus_key_now;
        if(target_game_shell()->state==UI_ADVANCED_DEMO&&focus_key_now!=focus_key_consumed){focus_key_consumed=focus_key_now;target_advanced_toggle(&application);}
        if(focus_key_now!=focus_key_consumed&&target_game_shell()->state!=UI_BASIC_DEMO){
            focus_key_consumed=focus_key_now;
            {
                app_focus_status=target_focus_try_key0(&application,
                    (volatile uint16_t *)(uintptr_t)TARGET_GAME_ADV_STAGE,&combined.advanced);
                if(target_focus_trial_state==TARGET_FOCUS_FAILED){display.frozen=true;return BLT_ERR_HW;}
            }
        }
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
        /* Owner wrappers poll the clock; accounted_frame alone samples Cr,
         * dispatches UI and commits. Do not also use default batch/cadence. */
        /* A serviced GPU/flip wait may already have committed a new model.
           Capture it before spending another simulation step, then overlap the
           next due step with its GPU jobs. Never present one model twice. */
        bool captured_model_ready=blt_demo_queue_enabled()&&app_gameplay_state()&&
            app_rendered_steps!=app_perf_steps;
        bool pipeline_foreground=false;
        if(captured_model_ready&&app_wait_pipeline){
            int pending=target_game_accounted_pending(demo9_ticks());
            if(app_wait_pipeline_foreground(pending,target_game_accounted_debt())){
                captured_model_ready=false;pipeline_foreground=true;
            }
        }
        if(!captured_model_ready){
        bool was_basic=target_game_shell()->state==UI_BASIC_DEMO;
        TargetAccountedFrame accounted=account_logic_frame();
        if(pipeline_foreground)app_wait_pipeline_foreground_steps+=accounted.delivered;
        if(was_basic&&target_game_shell()->state!=UI_BASIC_DEMO){
            focus_key_consumed=app_keys.presses[0];alpha_key_consumed=app_keys.presses[1];
        }
        switch(accounted.accounting){
        case TA_IDLE:
            /* Pending-flip service may have produced the next model already.
               Paint it without sampling/ACKing or delivering another UI tick. */
            if(app_rendered_steps==app_perf_steps)continue;
            break;
        case TA_CATCHING_UP:
            if(!accounted.delivered){display.frozen=true;return BLT_ERR_HW;}
            ++app_catchup_batches;
            uint64_t catchup_now=demo9_ticks();
            bool catchup_fits=app_catchup_fits(app_perf_last_present_ticks,catchup_now,UINT64_C(100000000),
                               app_perf_last_logic_ticks,app_perf_last_render_present_ticks);
            if(schedule_trace_active())schedule_trace_at(catchup_now,SCT_FOREGROUND,catchup_fits,
                app_perf_last_logic_ticks,app_perf_last_render_present_ticks,0);
            if(catchup_fits)continue;
            break; /* Retain debt, but allow a completed model to reach the display. */
        case TA_DELIVERED:
            if(!accounted.delivered){display.frozen=true;return BLT_ERR_HW;}
            break;
        default:
            app_record_fault(APP_FAULT_ACCOUNTING,BLT_ERR_TIMEOUT,0,0);
            if(app_recover_debt_error())continue;
            display.frozen=true;return BLT_ERR_TIMEOUT;
        }
        }
#else
        uint64_t logic_start=demo9_ticks();
        int due=game_cadence_poll(&cadence,demo9_ticks());
        if(due<0){display.frozen=true;return app_record_fault(APP_FAULT_CADENCE,BLT_ERR_TIMEOUT,0,0);}
        if(!due)continue; /* No controller ACK or UI tick before due time. */
        unsigned live_logic_previous=target_live_perf_enter(TARGET_PERF_LOGIC,demo9_ticks());
        target_game_batch((unsigned)due);
        uint64_t live_end=demo9_ticks();target_live_perf_step(live_end,app_live_session(),(unsigned)due);
        target_live_perf_leave(live_logic_previous,live_end);
        app_perf_last_logic_ticks=(uint32_t)(demo9_ticks()-logic_start);
        app_perf_logic_ticks+=app_perf_last_logic_ticks;
        app_perf_steps+=(unsigned)due;++app_perf_batches;
        if(!game_cadence_commit(&cadence,(unsigned)due)){
            display.frozen=true;return BLT_ERR_HW;
        }
        if(cadence.debt){++app_catchup_batches;continue;}
#endif
        /* Freeze admission through every borrow/commit in this capture. Cost
           may change during final GPU/flip service; it applies next frame. */
        uint32_t async_mode=blt_queue_async_prefix_enabled;
        bool async_admit=blt_demo_queue_prefix_admit(async_mode,app_perf_last_logic_ticks);
        blt_queue_async_prefix_admitted=async_admit;
        if(async_mode==2){if(async_admit)++app_async_admitted_frames;else ++app_async_deferred_frames;}
        app_rendered_steps=app_perf_steps;
        if(app_history_state==1){
            const UiGameAdapter *adapter=target_game_adapter();const Game *g=adapter?adapter->game:NULL;
            history_render_replay=target_bench_replay_position;
            history_render_ui=(uint32_t)target_game_shell()->state;
            history_render_stage=g?(uint32_t)g->stage:0;history_render_tick=g?g->tick:0;
            history_render_active=target_game_render_bullet_count(g);
        }
        uint64_t service_before=demo9_perf_present_service_ticks;
        uint64_t render_start=demo9_ticks();
        unsigned live_previous=target_live_perf_enter(TARGET_PERF_DRAW,render_start);
        uint32_t live_frame_session=app_live_capture(render_start),hw_before=app_hw_task_submissions;
        rc = target_game_combined_render_present(&combined,&application,target_game_shell(),target_game_adapter());
        uint64_t render_end=demo9_ticks();target_live_perf_leave(live_previous,render_end);
        app_perf_last_render_present_ticks=(uint32_t)(render_end-render_start-(demo9_perf_present_service_ticks-service_before));
        if(app_perf_last_render_present_ticks>perf_max_render)perf_max_render=app_perf_last_render_present_ticks;
        app_perf_render_present_ticks+=app_perf_last_render_present_ticks;
        app_perf_window_ticks=demo9_ticks()-perf_start;
        if (rc != BLT_OK) return app_record_fault(APP_FAULT_RENDER,rc,0,0); /* No next tick, close or ownership retry. */
        SCT_EVENT(SCT_FRAME_END,app_presents+1,app_rendered_steps,0,0);
        app_presents++;
        if(target_game_shell()->state==UI_BASIC_DEMO){
            rc=target_basic_presented(&application,&app_keys,&focus_key_consumed,&alpha_key_consumed,true);
            if(rc!=BLT_OK)return rc;
        }else alpha_key_consumed=app_keys.presses[1];
        target_live_perf_present(render_end,live_frame_session);
        app_live_path_session=live_frame_session;
        app_live_path=app_hw_task_submissions!=hw_before?TARGET_PERF_PATH_CPU_HW:TARGET_PERF_PATH_CPU;
        history_present();
        app_ready = 1;
        if(app_present_service_failure!=BLT_OK){
            if(app_recover_debt_error())continue;
            display.frozen=true;return app_present_service_failure;
        }
        if (app_close_arm == UINT32_C(0x434c4f53)) break;
        /* Retained debt includes all rendering/present elapsed time. */
    }
    target_game_stop();
    demo9_key_timer_stop(); timer_started = false;
    app_stage = 110;
    rc = demo9_display_close(&display);
    if (rc != BLT_OK) return rc;
    if (!intact()) { app_fail = 3; return BLT_ERR_HW; }
    app_closed = 1; app_stage = 200;
    return BLT_OK;
}

void main(void)
{
    const blt_mmio_t mmio = {mmio_read, mmio_write, 0};
    uint32_t asset, x, y;
#if defined(__riscv_flen)
    /* Keep FP enabled while establishing the same interrupt-off startup. */
    __asm__ volatile("csrw mstatus, %0\ncsrwi mie, 0" :: "r"(0x6000u) : "memory");
#else
    __asm__ volatile("csrwi mstatus, 0\ncsrwi mie, 0" ::: "memory");
#endif
    __asm__ volatile("csrw mtvec, %0" :: "r"(trap_entry) : "memory");
    display.buffers.mmio = mmio;
    app_magic = cflm_image_identity; /* Application identity used by the debugger and image loader. */
    app_stage = 1;
    if(!fpclass_selftest()){app_fail=2;app_rc=BLT_ERR_HW;goto done;}
    demo9_from_device();
    if (app_mode != DEMO9_HW || app_sprites != 64 ||
        app_seed != DEMO9_APP_SEED || REG(0xf8100130u) != BLT_ID_V1 ||
        (REG(0xf8100134u) != 0xdffu && REG(0xf8100134u) != 0x5ffu && REG(0xf8100134u) != 0x3ffu && REG(0xf8100134u) != 0x1ffu && REG(0xf8100134u) != 0xffu && REG(0xf8100134u) != 0x13u && REG(0xf8100134u) != 0x1fu && REG(0xf8100134u) != 0x3fu && REG(0xf8100134u) != 0x7fu) || !demo9_ddr_ready() ||
        (REG(0xf8100124u) & 5u) || REG(0xf8100128u) ||
        REG(0xf8100140u) || (REG(0xf8100144u) & 0x35u) || REG(0xf810015cu))
        { app_fail = 4; goto done; }
    guard_a = region_hash(DEMO9_FRAME_A - 64u, true);
    guard_b = region_hash(DEMO9_FRAME_B - 64u, true);
    app_rc = blt_driver_init(&mmio); if (app_rc != BLT_OK) goto done;
    app_rc=qualify_queue_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_affine_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_model_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_frame_read_alias();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_laser_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_laser_mask_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_laser_vertex_renderer();if(app_rc!=BLT_OK)goto done;
    app_rc=qualify_frame_clears();app_clear_selftest_result=(uint32_t)app_rc;
    if(app_rc!=BLT_OK){display.frozen=true;goto done;}
    app_pending = 1; app_stage = 2;
    for (asset = 0; asset < 4; asset++) for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
        PIXEL(DEMO9_ASSET_BASE + 2u*(asset*256u + y*16u + x)) = demo9_asset_pixel(asset, x, y);
    demo9_to_device();
    app_rc = demo9_fill(&display, DEMO9_FRAME_A, 0); if (app_rc != BLT_OK) goto done;
    app_rc = demo9_fill(&display, DEMO9_FRAME_B, 0); if (app_rc != BLT_OK) goto done;
    app_assets_hash = blt_checksum16((const blt_pixel_t *)(uintptr_t)DEMO9_ASSET_BASE, 1024);
    app_rc = demo9_app_init(&application, &display,
        (blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A, (blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,
        (blt_pixel_t *)(uintptr_t)DEMO9_ASSET_BASE);
    if (app_rc != BLT_OK) goto done;
    TargetAdvancedPolicy demo_policy={true,true,true,true,ADV_CACHE_TARGET};
    app_rc=target_advanced_configure(&application,&demo_policy);if(app_rc!=BLT_OK)goto done;
    if (!intact()) { app_fail = 3; goto done; }
    app_rc = demo9_display_open(&display, &mmio); if (app_rc != BLT_OK) goto done;
    app_rc = target_game_combined_configure(&combined,&application,
        (volatile uint16_t *)(uintptr_t)TARGET_GAME_ADV_STAGE,&clear_policy,&advanced_policy);
    if(app_rc != BLT_OK) { display.frozen=true; goto done; }
    app_rc=target_focus_configure_platform(&application,(volatile uint16_t *)(uintptr_t)TARGET_GAME_ADV_STAGE,&combined.advanced);
    app_focus_status=app_rc;
    app_rc=target_focus_startup_result(app_rc); /* pre-submit refusal only */
    if(app_rc!=BLT_OK){display.frozen=true;goto done;}
    app_clear_enabled=combined.clear.enabled;
    app_advanced_enabled=combined.advanced.enabled;
    if(combined.advanced.enabled)stage_guard_hash=stage_guards();
    demo9_controls_init(&app_controls);
    app_rc = interactive();
done:
    app_record_fault(APP_FAULT_FINAL,app_rc,0,0);
    target_game_stop();
    if (timer_started) demo9_key_timer_stop();
    if (!app_fail && app_rc != BLT_OK) app_fail = app_rc == BLT_ERR_TIMEOUT ? 1u : 2u;
    app_display_status = REG(0xf8100144u); app_display_error = REG(0xf810015cu);
    app_draw_status = REG(0xf8100124u); app_terminal = 1;
    demo9_to_device(); app_hold();
}

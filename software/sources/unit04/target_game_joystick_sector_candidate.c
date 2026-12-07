/* PS2 input routing, UI state and fixed-step game scheduling. */
#include "target_game.h"
#include "target_marker_clock.h"
#include "joystick_step_bridge.h"
#include "controller_ui_events.h"
#include "target_game_accounted.h"
#include <stdlib.h>
#include <stdint.h>
/* One process-lifetime object, just as the former static adapter. Records and
 * backend context stay owned across stop/restart; the existing DDR heap holds
 * the large record store instead of consuming the fixed pre-stack region. */
static UiGameAdapter *game_adapter;
static JsBridge joystick_bridge;
static UiShell game_shell;
static int started;
static uint64_t title_owner_epoch;
static int title_epoch_exhausted,title_mode,title_bridge_busy,title_bridge_frozen;
static TitleAccounting title_accounting;
static TargetMarkerClock marker_clock;
static const Game *marker_game;
/* Optional developer fixture. Data is installed by the DDR debugger in the
 * otherwise unused graphics span 0x02400000..0x02500000. Normal boot leaves
 * length/enabled zero. Each byte supplies one legal native input, never a
 * clock, game state, life count or collision override. */
volatile uint32_t target_bench_mode,target_bench_lastword;
volatile uint32_t target_bench_replay_length,target_bench_replay_position;
volatile uint32_t target_bench_replay_enabled,target_bench_replay_error;
extern volatile uint32_t app_bench_boot_config[7];
/* stage,tick,status,lives,misses,cleared,outcome,power,immunity,phase,sub,kind,tick */
volatile uint32_t target_bench_level_state[13];
static int benchmark_prepared;
static UiBackend native_backend;
#include "attract_owner.inc"
static UiOutcome benchmark_step(void *ctx,UiGameInput input)
{
    if(game_adapter->game)
        game_adapter->game->stress_immunity=game_adapter->attract||game_adapter->stress!=0||game_shell.invincible;
    if(target_bench_replay_enabled){
        unsigned pos=target_bench_replay_position;
        if(pos>=target_bench_replay_length){target_bench_replay_enabled=0;}
        else{
            unsigned byte=((const uint8_t *)(uintptr_t)UINT32_C(0x02400000))[pos];
            if((byte&3)>2||((byte>>2)&3)>2){
                target_bench_replay_error=1;target_bench_replay_enabled=0;
            }else{
                input=(UiGameInput){(int)(byte&3)-1,(int)((byte>>2)&3)-1,
                    !!(byte&16),!!(byte&32),!!(byte&64),!!(byte&128)};
                target_bench_replay_position=pos+1;
            }
        }
    }
    if(game_adapter->attract&&game_adapter->game){
        const Game *demo=game_adapter->game;
        input=(UiGameInput){.dx=attract_horizontal_input(demo->x),.dy=0,
            .fire=1,.focus=1,.advance=demo->tick%60u==0,.bomb=0};
    }
    UiOutcome outcome=native_backend.step(ctx,input);
    const Game *g=game_adapter->game;
    if(g&&g->stage==7&&g->stress_immunity){
        target_bench_level_state[0]=g->stage;target_bench_level_state[1]=g->tick;
        target_bench_level_state[2]=g->status;target_bench_level_state[3]=g->lives;
        target_bench_level_state[4]=g->misses;target_bench_level_state[5]=g->stage_cleared;
        target_bench_level_state[6]=outcome;target_bench_level_state[7]=g->power;
        target_bench_level_state[8]=g->stress_immunity;target_bench_level_state[9]=g->phase_sequence;
        target_bench_level_state[10]=(uint32_t)g->last_phase_sub;
        target_bench_level_state[11]=(uint32_t)g->last_phase_kind;
        target_bench_level_state[12]=g->last_phase_tick;
    }
    return outcome;
}
int target_game_start(void)
{
    if (title_bridge_busy) return 0;
    if (started) return 1;
    if (!target_game_memory_ready()) return 0;
    if(!game_adapter)game_adapter=calloc(1,sizeof *game_adapter);
    if(!game_adapter)return 0;
    native_backend=ui_game_backend(game_adapter);
    UiBackend input_backend=native_backend;input_backend.step=benchmark_step;
    if(!js_bridge_init(&joystick_bridge,input_backend))return 0;
    ui_init(&game_shell,js_bridge_backend(&joystick_bridge));
    joystick_snapshot_start();
    target_marker_clock_reset(&marker_clock);marker_game=0;
    target_bench_replay_enabled=0;
    started = 1;
    if(title_owner_epoch==UINT64_MAX)title_epoch_exhausted=1;
    else title_owner_epoch++;
    return 1;
}
void target_game_batch(unsigned steps)
{
    JsSnapshot sample={0};
    CrResult result;
    if(title_bridge_busy||title_mode||!started||!steps||steps>4)return;
    result=joystick_snapshot_take(&sample);
    attract_note_sample(result,&sample);
    for(unsigned k=0;k<steps;k++){
        CrResult step_result=js_bridge_prepare(&joystick_bridge,&game_shell,result,&sample,k==0);
        controller_ui_sample(&game_shell,step_result,&sample.digital);
        js_bridge_finish(&joystick_bridge,&game_shell);
        /* Presentation clock follows every logical state, including batch steps.
         * Reads only; no gameplay fields/inputs/trajectory changes. */
        const Game *g=game_adapter->game;
        target_marker_clock_observe(&marker_clock,g!=0,g?g->tick:0,g?g->focus:0);
        marker_game=g;
        /* Edges belong to the first logical step only. Held and unsafe status
         * persist across this bounded batch; no extra MMIO reads/ACKs. */
        sample.digital.pressed=0;sample.digital.released=0;
    }
}
void target_game_frame(void) { target_game_batch(1); }
void target_game_stop(void)
{
    if (title_bridge_busy || !started) return;
    js_bridge_disarm(&joystick_bridge);
    ui_game_dispose(game_adapter);
    target_bench_replay_enabled=0;
    target_marker_clock_reset(&marker_clock);marker_game=0;
    started = 0;
    title_mode=0; /* Old accounted session cannot be reinitialized/reopened. */
}
const UiShell *target_game_shell(void) { return &game_shell; }
const UiGameAdapter *target_game_adapter(void) { return game_adapter; }

const TargetMarkerClock *target_game_marker_clock(void) { return &marker_clock; }

unsigned target_game_marker_alpha8(const Game *g)
{ return g&&g==marker_game?target_marker_clock_alpha8(&marker_clock):0; }

static int title_ready(void)
{return started&&game_shell.state==UI_TITLE&&!game_adapter->game;}
/* Same native fresh/retry constructor as the menu, at a foreground boundary.
 * Retains records and native disposal; never changes combat state or inputs. */
/* Version2 adds selected main stages/routes, practice and Extra free entry. */
__attribute__((used,retain)) const uint32_t target_bench_entry_version=2;
int target_game_benchmark_start_main(void)
{
 if(title_bridge_busy||!started)return 0;
 target_attract_enabled=0;
 /* The existing foreground mailbox can enter the basic demo through the same
  * menu events as the controller, after the previous frame has finished. */
 if(target_bench_mode>=6&&target_bench_mode<=8){
  unsigned limit=target_bench_mode==8?UI_PURE_STRESS_ENEMIES:UI_STRESS_ENEMIES;
  if(!title_ready()||target_bench_lastword>limit||target_bench_lastword%UI_STRESS_BATCH)return 0;
  UiBackend backend=joystick_bridge.inner;
  int command=target_bench_mode==8?6:target_bench_mode==7?3:0;
  if(!backend.stress||!backend.stress(backend.context,command))return 0;
  for(unsigned n=0;n<target_bench_lastword;n+=UI_STRESS_BATCH)if(!backend.stress(backend.context,1))return 0;
  unsigned style=(app_bench_boot_config[6]>>4)&7u;if(style>=UI_STRESS_STYLE_COUNT)return 0;
  for(unsigned n=0;n<style;n++)if(!backend.stress(backend.context,5))return 0;
  game_shell.launch=game_adapter->launch;game_shell.state=UI_BOSS_STRESS;game_shell.selection=0;
  game_shell.attract=game_shell.attract_exit=game_shell.invincible=0;
  game_shell.previous=0;game_shell.gate=UI_FIRE|UI_BOMB|UI_PAUSE|UI_CONFIRM|UI_CANCEL|UI_ADVANCE;
  game_shell.event_neutral_required=1;target_bench_replay_position=target_bench_replay_error=0;
  target_bench_replay_enabled=target_bench_replay_length!=0;return 1;
 }
 if(target_bench_mode==5){
  if(!title_ready())return 0;
  ui_update_events(&game_shell,0,0,0,1);game_shell.selection=2;
  ui_update_events(&game_shell,UI_CONFIRM,UI_CONFIRM,0,1);
  ui_update_events(&game_shell,0,0,UI_CONFIRM,1);
  ui_update_events(&game_shell,UI_CONFIRM,UI_CONFIRM,0,1);
  ui_update_events(&game_shell,0,0,UI_CONFIRM,1);
  return game_shell.state==UI_BASIC_DEMO;
 }
 UiBackend backend=joystick_bridge.inner;
 if(target_bench_mode>4||target_bench_replay_length>UINT32_C(0x100000))return 0;
 UiLaunch launch={(UiMode)target_bench_mode,target_bench_mode!=UI_MAIN&&target_bench_mode!=UI_SPELL_PRACTICE_RUN,(int)target_bench_lastword};
 if(target_bench_mode==4)launch=(UiLaunch){UI_EXTRA_RUN,0,205};
 if(target_bench_mode==UI_MAIN&&target_bench_lastword>=1&&target_bench_lastword<=7){
  launch.lastword_id=205;launch.main_stage=target_bench_lastword==7?6:(int)target_bench_lastword;
  launch.final_route=target_bench_lastword==7?7:6;
 }
 if(!backend.start||!backend.start(backend.context,launch))return 0;
 game_shell.attract=game_shell.attract_exit=0;target_attract_active=target_attract_remaining=0;
 game_shell.invincible=launch.mode==UI_MAIN&&launch.final_route==7&&(app_bench_boot_config[6]&1);
 game_adapter->game->stress_immunity=game_shell.invincible;
 game_shell.launch=launch;game_shell.state=UI_PLAYING;game_shell.selection=0;
 game_shell.gate=UI_FIRE|UI_BOMB|UI_PAUSE|UI_CONFIRM|UI_CANCEL|UI_ADVANCE;
 game_shell.previous=0;game_shell.event_neutral_required=1;
 target_bench_replay_position=0;target_bench_replay_error=0;
 target_bench_replay_enabled=target_bench_replay_length!=0;
 return 1;
}
/* Diagnostic startup only: replay the actual native constructor and inputs
 * before opening the first wall-clock session. None of these preparation steps
 * is reported as a rendered frame. Ordinary boot never calls this function. */
int target_game_benchmark_prepare(unsigned steps)
{
 if(target_bench_mode>=6&&target_bench_mode<=8&&steps==0){
  if(!target_game_benchmark_start_main())return 0;benchmark_prepared=1;return 1;
 }
 if(title_mode||title_bridge_busy||!title_ready()||
    !target_bench_replay_length||steps>target_bench_replay_length)return 0;
 if(!target_game_benchmark_start_main())return 0;
 for(unsigned i=0;i<steps;i++){
  if(benchmark_step(game_adapter,(UiGameInput){0})!=UI_RUNNING||
     target_bench_replay_error||target_bench_replay_position!=i+1)return 0;
 }
 const Game *g=game_adapter->game;
 if(!g)return 0;
 target_marker_clock_observe(&marker_clock,1,g->tick,g->focus);marker_game=g;
 benchmark_prepared=1;return 1;
}
/* Explicit optional foreground API. Default entry never calls these functions. */
TaResult target_game_accounted_open(uint64_t now)
{
 int prepared=benchmark_prepared&&started&&game_adapter->game&&(game_shell.state==UI_PLAYING||(target_bench_mode>=6&&target_bench_mode<=8&&game_shell.state==UI_BOSS_STRESS));
 if(title_bridge_busy||title_mode||title_epoch_exhausted||(!title_ready()&&!prepared))return TA_REFUSED_OWNER;
 TaResult r=ta_init(&title_accounting,title_owner_epoch,now);
 if(r==TA_IDLE){title_mode=1;title_bridge_frozen=0;benchmark_prepared=0;}
 return r;
}
uint64_t target_game_wall_steps_discarded(void){return title_accounting.wall_steps_discarded;}
void target_game_accounted_diagnostics(TitleAccounting*out){if(out)*out=title_accounting;}
uint32_t target_game_accounted_debt(void){return title_accounting.cadence.debt;}
int target_game_accounted_pending(uint64_t now)
{
 if(title_bridge_busy||!title_mode||!started||
    title_owner_epoch!=title_accounting.epoch||title_bridge_frozen)return 1;
 return ta_pending(&title_accounting,now);
}
typedef struct {JsSnapshot sample;CrResult result;unsigned sampled;} TitleDelivery;
static TaStep title_deliver_real_ui(void *opaque)
{
 TitleDelivery *d=opaque;
 int fresh_sample=!d->sampled;
 if(!d->sampled){d->result=joystick_snapshot_take(&d->sample);d->sampled=1;attract_note_sample(d->result,&d->sample);}
 CrResult step_result=js_bridge_prepare(&joystick_bridge,&game_shell,d->result,&d->sample,fresh_sample);
 controller_ui_sample(&game_shell,step_result,&d->sample.digital);
 js_bridge_finish(&joystick_bridge,&game_shell);
 const Game *g=game_adapter->game;
 target_marker_clock_observe(&marker_clock,g!=0,g?g->tick:0,g?g->focus:0);marker_game=g;
 d->sample.digital.pressed=0;d->sample.digital.released=0;
 return TA_NORMAL_STEP;
}
static TargetAccountedFrame title_clock_failed(TargetAccountedFrame out)
{
 title_bridge_frozen=1;title_bridge_busy=0;out.accounting=TA_CLOCK_FAULT;
 /* Preserve the original clock fault; never invent a successful timestamp. */
 return out;
}
TargetAccountedFrame target_game_accounted_frame(TargetTitleClock clock,void *clock_ctx)
{
 TargetAccountedFrame out={.accounting=TA_REFUSED_OWNER};
 if(title_bridge_busy){out.accounting=TA_BUSY;return out;}
 if(!title_mode||!started||title_owner_epoch!=title_accounting.epoch)return out;
 if(title_bridge_frozen){out.accounting=TA_FROZEN;return out;}
 if(!clock){out.accounting=TA_BAD_ARGUMENT;return out;}
 title_bridge_busy=1;
 uint64_t now;
 if(!clock(clock_ctx,&now))return title_clock_failed(out);
 TitleDelivery delivery={0};TaBatch batch={0};
 out.accounting=((game_shell.state==UI_PLAYING||game_shell.state==UI_BOSS_STRESS)?ta_slice:ta_batch)(
     &title_accounting,now,title_deliver_real_ui,&delivery,&batch);
 out.delivered=batch.delivered;
 if(title_accounting.frozen)title_bridge_frozen=1;
 title_bridge_busy=0;return out;
}
#include "accounted_recovery.inc"

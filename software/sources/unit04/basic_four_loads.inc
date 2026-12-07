/* NR1 reference contract: HW/64 default, successful-present key apply,
 * one animation advance per presented frame,1s warmup/10s measurements.
 * Four independent loads x two modes; Render excludes OSD/present work. */
#include "demo9_keys.h"
#include "native_bitblt_test.inc"
static demo9_mode_t basic_mode=DEMO9_HW;
static uint64_t basic_session,basic_epoch;
static int basic_active,basic_reset,basic_rejected,basic_hw_completed;
static int basic_keys_ready,basic_measuring,basic_pending;
static demo9_controls_t basic_controls;
static blt_demo_scene_t *basic_scene_ptr;
#define basic_scene (*basic_scene_ptr)
static uint64_t basic_scene_epoch,basic_start,basic_render_ticks,basic_elapsed;
volatile uint32_t app_basic_mode=DEMO9_HW,app_basic_sprites=64,app_basic_frames,app_basic_phase;
volatile uint32_t app_basic_switches,app_basic_last_keys;
demo9_results_t app_basic_results;
void target_basic_prepare(const UiShell *u)
{
 bitblt_prepare(u);
 int active=u&&u->state==UI_BASIC_DEMO&&!bitblt_active;
 if(active&&(!basic_active||basic_session!=u->basic_serial)){
  demo9_controls_init(&basic_controls);basic_mode=DEMO9_HW;
  app_basic_mode=DEMO9_HW;app_basic_sprites=64;
  basic_session=u->basic_serial;basic_reset=1;basic_rejected=0;
  basic_keys_ready=0;memset(&app_basic_results,0,sizeof app_basic_results);
 }
 if(active!=basic_active||basic_reset){++basic_epoch;basic_reset=0;}
 basic_active=active;basic_hw_completed=0;
 if(!active){basic_pending=0;app_basic_phase=0;}
}
int target_basic_used_hw(void){return bitblt_active?bitblt_hw_completed:basic_hw_completed;}
static void basic_selection_changed(void)
{
 basic_mode=(demo9_mode_t)basic_controls.mode;
 app_basic_mode=basic_controls.mode;app_basic_sprites=basic_controls.sprites;
 app_basic_results.load[demo9_load_index(app_basic_sprites)][app_basic_mode].valid=false;
 basic_reset=1;basic_rejected=0;basic_pending=0;
}
blt_result_t target_basic_toggle(demo9_app_t *app)
{
 if(!app||!app->display)return BLT_ERR_BUSY;
 if(bitblt_active){
  blt_result_t rc=demo9_frame_begin(app->display,app->display->buffers.back_addr);
  if(rc!=BLT_OK)return rc;
  bitblt_controls.mode^=1u;app_bitblt_mode=bitblt_controls.mode;
  bitblt_restart();return BLT_OK;
 }
 if(!basic_active)return BLT_ERR_BUSY;
 blt_result_t rc=demo9_frame_begin(app->display,app->display->buffers.back_addr);
 if(rc!=BLT_OK)return rc;
 if(basic_mode==DEMO9_CPU&&(blt_driver_caps()&0x13u)!=0x13u){basic_rejected=1;return BLT_ERR_UNSUPPORTED;}
 basic_controls.mode^=1u;basic_selection_changed();return BLT_OK;
}
static blt_result_t basic_render(demo9_app_t *app,const UiShell *u)
{
 if(bitblt_active)return bitblt_render(app,u);
 (void)u;blt_result_t rc;
 if(!basic_scene_ptr)basic_scene_ptr=calloc(1,sizeof *basic_scene_ptr);
 if(!basic_scene_ptr)return BLT_ERR_HW;
 if(basic_scene_epoch!=basic_epoch){
  rc=blt_demo_scene_init(&basic_scene,DEMO9_WIDTH,DEMO9_HEIGHT,(uint16_t)app_basic_sprites,DEMO9_APP_SEED);
  if(rc!=BLT_OK)return rc;
  basic_scene_epoch=basic_epoch;basic_start=demo9_ticks();
  basic_render_ticks=0;app_basic_frames=0;basic_measuring=0;app_basic_phase=1;
 }
 if(basic_pending)return BLT_ERR_BUSY;
 rc=demo9_app_render(app,&basic_scene,basic_mode,&basic_elapsed);
 if(rc!=BLT_OK)return rc;
 basic_hw_completed=basic_mode==DEMO9_HW;
 rc=demo9_app_overlay(app,app_basic_sprites,basic_mode,&app_basic_results);
 if(rc!=BLT_OK)return rc;
 Paint p={.cpu=&app->cpu,.frame=app->frame};
 TRY(label(&p,8,76,"KEY0 CPU HW  KEY1 32 64 128 256  BACK DEMO CENTER",0x07ff));
 TRY(label(&p,8,88,basic_measuring?"10S WINDOW  RENDER DRAW ONLY  PRESENT END TO END":"1S WARMUP  RESULTS ARE SEPARATE FOR EACH LOAD",0xfd20));
 extern volatile uint32_t app_basic_cpu_clear;
 TRY(label(&p,8,100,basic_mode==DEMO9_CPU?"CPU CLEAR  CPU SPRITES":
   app_basic_cpu_clear&&blt_demo_queue_enabled()?"CPU CLEAR  GPU SPRITES":"GPU CLEAR  GPU SPRITES",0x07ff));
 basic_pending=1;return BLT_OK;
}
blt_result_t target_basic_presented(demo9_app_t *app,const demo9_keys_t *keys,uint32_t *key0,uint32_t *key1,bool allow_keys)
{
 if(!app||!app->display||!keys||!key0||!key1)return BLT_ERR_NULL;
 if(bitblt_active)return bitblt_presented(app,keys,key0,key1,allow_keys);
 if(!basic_active||!basic_pending||app->display->frozen||app->display->buffers.flip_pending)return BLT_ERR_BUSY;
 uint32_t changes=0;
 if(allow_keys){
  if(!basic_keys_ready){basic_controls.consumed[0]=*key0;basic_controls.consumed[1]=*key1;basic_keys_ready=1;}
  changes=demo9_controls_apply(&basic_controls,keys,true);
  *key0=basic_controls.consumed[0];*key1=basic_controls.consumed[1];
 }
 /* An entry frame can still belong to the draining UI clock. Retire every
  * successful frame, but retain queued keys until the benchmark owns it. */
 basic_pending=0;
 if(changes){
  ++app_basic_switches;app_basic_last_keys=changes;
  basic_selection_changed();return BLT_OK;
 }
 blt_demo_scene_advance(&basic_scene);
 uint64_t end=demo9_ticks();
 if(!basic_measuring){
  if(end-basic_start>=DEMO9_TIMER_HZ){basic_measuring=1;basic_start=end;app_basic_phase=2;}
  return BLT_OK;
 }
 ++app_basic_frames;basic_render_ticks+=basic_elapsed;
 if(end-basic_start>=10*DEMO9_TIMER_HZ){
  blt_result_t rc=demo9_result_save(&app_basic_results,app_basic_sprites,basic_mode,app_basic_frames,basic_render_ticks,end-basic_start);
  if(rc!=BLT_OK)return rc;
  app_basic_frames=0;basic_render_ticks=0;basic_start=end;
 }
 return BLT_OK;
}

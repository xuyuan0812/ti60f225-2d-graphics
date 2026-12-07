/* Native Fill/Copy demonstration. The card occupies otherwise unused DDR
 * between frame-A assets and frame B; no game/Alpha arena is borrowed. */
#include <stdio.h>
#include "bitblt_driver.h"
#include "bitblt_scalar16.h"
#define BITBLT_TEST_SOURCE UINT32_C(0x01200000)
#define BITBLT_TEST_PITCH 256u
typedef struct {
 uint64_t fill_ticks,copy_ticks,render_ticks,window_ticks;
 uint32_t frames,valid;
} BitbltTestResult;
BitbltTestResult (*app_bitblt_results)[4][3];
volatile uint32_t app_bitblt_mode,app_bitblt_test,app_bitblt_side;
volatile uint32_t app_bitblt_cpu_scalar;
/* Preserve the optimized CPU result at0 and HW at1; scalar has its own slot. */
static unsigned bitblt_result_mode(unsigned mode)
{return mode==DEMO9_HW?1u:app_bitblt_cpu_scalar?2u:0u;}
volatile uint32_t app_bitblt_frames,app_bitblt_phase,app_bitblt_fill_calls,app_bitblt_copy_calls;
volatile uint32_t app_bitblt_last_fill_ticks,app_bitblt_last_copy_ticks,app_bitblt_last_render_ticks;
static int bitblt_active,bitblt_hw_completed,bitblt_keys_ready,bitblt_pending,bitblt_reset;
static uint64_t bitblt_session,bitblt_start,bitblt_fill_sum,bitblt_copy_sum,bitblt_render_sum;
static uint32_t bitblt_animation;
static demo9_controls_t bitblt_controls;
static const char *bitblt_test_name(unsigned test)
{static const char *names[]={"SOLID FILL","BLOCK COPY","FILL AND COPY"};return names[test];}
static void bitblt_card(unsigned side)
{
 uint16_t *card=(uint16_t *)(uintptr_t)BITBLT_TEST_SOURCE;
 for(unsigned y=0;y<side;y++)for(unsigned x=0;x<side;x++){
  uint16_t color=((x/8+y/8)&1)?0x07ff:0x001f;
  if(x==y||x+y==side-1)color=0xffe0;
  if(!x||!y||x==side-1||y==side-1)color=0xffff;
  card[y*BITBLT_TEST_PITCH+x]=color;
 }
 demo9_to_device();
}
static void bitblt_restart(void)
{
 if(app_bitblt_results)app_bitblt_results[app_bitblt_test][demo9_load_index(app_bitblt_side)][bitblt_result_mode(app_bitblt_mode)].valid=0;
 bitblt_reset=1;bitblt_pending=0;
}
static void bitblt_prepare(const UiShell *u)
{
 int active=u&&u->state==UI_BASIC_DEMO&&u->demo_selection==UI_DEMO_BITBLT;
 if(active&&(!bitblt_active||bitblt_session!=u->basic_serial)){
  if(!app_bitblt_results)app_bitblt_results=calloc(3,sizeof *app_bitblt_results);
  if(app_bitblt_results)memset(app_bitblt_results,0,3*sizeof *app_bitblt_results);
  demo9_controls_init(&bitblt_controls);bitblt_controls.sprites=128;
  app_bitblt_cpu_scalar=u->bitblt_cpu_scalar!=0;
  app_bitblt_mode=DEMO9_HW;app_bitblt_side=128;app_bitblt_test=(unsigned)u->selection;
  bitblt_session=u->basic_serial;bitblt_keys_ready=0;bitblt_reset=1;
 }
 if(active&&app_bitblt_test!=(unsigned)u->selection){app_bitblt_test=(unsigned)u->selection;bitblt_restart();}
 if(active&&app_bitblt_cpu_scalar!=(unsigned)(u->bitblt_cpu_scalar!=0)){
  app_bitblt_cpu_scalar=u->bitblt_cpu_scalar!=0;
  if(app_bitblt_mode==DEMO9_CPU)bitblt_restart();
 }
 bitblt_active=active;bitblt_hw_completed=0;
 if(!active){bitblt_pending=0;app_bitblt_phase=0;}
}
static blt_result_t bitblt_fill(demo9_app_t *app,unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color)
{
 uint64_t began=demo9_ticks();blt_result_t rc;
 if(app_bitblt_mode==DEMO9_HW){
  demo9_to_device();
  rc=demo9_finish_task(app->display,blt_driver_fill(app->frame+2u*(y*640u+x),640,w,h,color,1),began);
 }else if(app_bitblt_cpu_scalar){
  bitblt_scalar16_fill((volatile uint16_t *)(uintptr_t)(app->frame+2u*(y*640u+x)),640,w,h,color);rc=BLT_OK;
 }else rc=blt_cpu_fill((uint16_t *)(uintptr_t)app->frame,640,x,y,w,h,color);
 app_bitblt_last_fill_ticks+=(uint32_t)(demo9_ticks()-began);++app_bitblt_fill_calls;return rc;
}
static blt_result_t bitblt_copy(demo9_app_t *app,unsigned x,unsigned y,unsigned side)
{
 uint64_t began=demo9_ticks();uint32_t destination=app->frame+2u*(y*640u+x);blt_result_t rc;
 if(app_bitblt_mode==DEMO9_HW){
  demo9_to_device();
  rc=demo9_finish_task(app->display,blt_driver_copy(BITBLT_TEST_SOURCE,BITBLT_TEST_PITCH,
      destination,640,side,side,1),began);
 }else if(app_bitblt_cpu_scalar){
  bitblt_scalar16_copy((volatile uint16_t *)(uintptr_t)destination,640,
      (const volatile uint16_t *)(uintptr_t)BITBLT_TEST_SOURCE,BITBLT_TEST_PITCH,side,side);rc=BLT_OK;
 }else rc=blt_cpu_copy((uint16_t *)(uintptr_t)destination,640,
     (const uint16_t *)(uintptr_t)BITBLT_TEST_SOURCE,BITBLT_TEST_PITCH,side,side);
 app_bitblt_last_copy_ticks+=(uint32_t)(demo9_ticks()-began);++app_bitblt_copy_calls;return rc;
}
static blt_result_t bitblt_number(Paint *p,int x,int y,uint64_t scaled,unsigned digits,int valid)
{
 char text[32];unsigned divisor=digits==1?10:100;
 if(!valid)strcpy(text,"--");
 else if(digits==1)snprintf(text,sizeof text,"%lu.%01lu",(unsigned long)(scaled/divisor),(unsigned long)(scaled%divisor));
 else snprintf(text,sizeof text,"%lu.%02lu",(unsigned long)(scaled/divisor),(unsigned long)(scaled%divisor));
 return label(p,x,y,text,0xffff);
}
static blt_result_t bitblt_render(demo9_app_t *app,const UiShell *u)
{
 (void)u;unsigned side=app_bitblt_side;
 if(!app_bitblt_results)return BLT_ERR_HW;
 if(bitblt_reset){
  bitblt_card(side);bitblt_animation=0;bitblt_start=demo9_ticks();
  bitblt_fill_sum=bitblt_copy_sum=bitblt_render_sum=0;app_bitblt_frames=0;
  app_bitblt_phase=1;bitblt_reset=0;
 }
 uint16_t color=(const uint16_t[]){0xf800,0x07e0,0xfd20,0x781f}[(bitblt_animation/60)%4];
 unsigned x=336+((bitblt_animation*3u)%(289u-side)&~1u);
 unsigned y=184+(bitblt_animation*2u)%(257u-side);
 app->frame=app->display->buffers.back_addr;
 uint64_t began=demo9_ticks();
 TRY(demo9_frame_begin(app->display,app->frame));demo9_from_device();
 app_bitblt_last_fill_ticks=app_bitblt_last_copy_ticks=0;
 app_bitblt_fill_calls=app_bitblt_copy_calls=0;
 /* Full-frame clear belongs to the measured scene and selected backend. */
 TRY(bitblt_fill(app,0,0,640,480,0x0841));
 if(app_bitblt_test!=1)TRY(bitblt_fill(app,x-(app_bitblt_test==2?8:0),y-(app_bitblt_test==2?8:0),
     side+(app_bitblt_test==2?16:0),side+(app_bitblt_test==2?16:0),color));
 if(app_bitblt_test!=0)TRY(bitblt_copy(app,x,y,side));
 demo9_from_device();demo9_to_device();
 app_bitblt_last_render_ticks=(uint32_t)(demo9_ticks()-began);
 bitblt_hw_completed=app_bitblt_mode==DEMO9_HW;
 /* CPU annotations and reference swatch are outside both timed scene paths. */
 Paint p={.cpu=&app->cpu,.frame=app->frame};char text[80];
 TRY(rect(&p,0,0,640,168,0));TRY(rect(&p,0,448,640,32,0));
 TRY(label(&p,16,12,"BITBLT TEST",0xffff));TRY(label(&p,16,30,bitblt_test_name(app_bitblt_test),0x07ff));
 snprintf(text,sizeof text,"RECT %lu X %lu  MODE %s",(unsigned long)side,(unsigned long)side,
     app_bitblt_mode==DEMO9_HW?"HW":"CPU");TRY(label(&p,16,48,text,0xffff));
 TRY(label(&p,16,66,app_bitblt_mode==DEMO9_HW?(app_bitblt_cpu_scalar?"NATIVE HW / CPU REF 16-BIT":"NATIVE HW / CPU REF OPT"):
     app_bitblt_cpu_scalar?"CPU 16-BIT PIXEL LOOP":"CPU OPT FILL / COPY",0x07ff));
 TRY(label(&p,16,84,app_bitblt_phase==1?"1S WARMUP":"10S WINDOW  SCENE TIMED  CPU UI EXCLUDED",0xfd20));
 const int columns[]={16,84,184,300,456};
 const char *headers[]={"MODE","FILL MS","COPY MS","RENDER FPS","PRESENT FPS"};
 for(unsigned k=0;k<5;k++)TRY(label(&p,columns[k],102,headers[k],0x07ff));
 for(unsigned mode=0;mode<2;mode++){
  BitbltTestResult *v=&app_bitblt_results[app_bitblt_test][demo9_load_index(side)][bitblt_result_mode(mode)];
  int row=120+(int)mode*18;
  TRY(label(&p,16,row,mode?"HW":app_bitblt_cpu_scalar?"CPU16":"CPU OPT",0xffff));
  TRY(bitblt_number(&p,84,row,v->frames?v->fill_ticks*100000/(DEMO9_TIMER_HZ*v->frames):0,2,v->valid));
  TRY(bitblt_number(&p,184,row,v->frames?v->copy_ticks*100000/(DEMO9_TIMER_HZ*v->frames):0,2,v->valid));
  TRY(bitblt_number(&p,300,row,v->render_ticks?(uint64_t)v->frames*DEMO9_TIMER_HZ*10/v->render_ticks:0,1,v->valid));
  TRY(bitblt_number(&p,456,row,v->window_ticks?(uint64_t)v->frames*DEMO9_TIMER_HZ*10/v->window_ticks:0,1,v->valid));
 }
 snprintf(text,sizeof text,"FILL CALLS %lu  COPY CALLS %lu  FRAME CLEAR INCLUDED",
     (unsigned long)app_bitblt_fill_calls,(unsigned long)app_bitblt_copy_calls);
 TRY(label(&p,16,156,text,0xffff));
 TRY(label(&p,24,174,app_bitblt_test?"SOURCE CARD":"FILL COLOR",0x07ff));
 TRY(label(&p,336,174,"RESULT",0x07ff));
 if(app_bitblt_test)TRY(blt_cpu_copy((uint16_t *)(uintptr_t)(app->frame+2u*(184*640+24)),640,
      (const uint16_t *)(uintptr_t)BITBLT_TEST_SOURCE,BITBLT_TEST_PITCH,side,side));
 else TRY(rect(&p,24,184,side,side,color));
 TRY(label(&p,16,454,"TEST  LEFT / RIGHT / X    CPU/HW  KEY0    SIZE  KEY1    BACK  O",0x07ff));
 TRY(label(&p,16,468,"CPU REF  UP 16-BIT / DOWN OPT   CPU 250MHZ   RENDER NO 60 CAP",0xffff));
 demo9_to_device();bitblt_pending=1;return BLT_OK;
}
static blt_result_t bitblt_presented(demo9_app_t *app,const demo9_keys_t *keys,uint32_t *key0,uint32_t *key1,bool allow_keys)
{
 if(!bitblt_pending||app->display->frozen||app->display->buffers.flip_pending)return BLT_ERR_BUSY;
 uint32_t changes=0;
 if(allow_keys){
  if(!bitblt_keys_ready){bitblt_controls.consumed[0]=*key0;bitblt_controls.consumed[1]=*key1;bitblt_keys_ready=1;}
  changes=demo9_controls_apply(&bitblt_controls,keys,true);
  *key0=bitblt_controls.consumed[0];*key1=bitblt_controls.consumed[1];
 }
 bitblt_pending=0;++bitblt_animation;
 if(changes){app_bitblt_mode=bitblt_controls.mode;app_bitblt_side=bitblt_controls.sprites;bitblt_restart();return BLT_OK;}
 uint64_t end=demo9_ticks();
 if(app_bitblt_phase==1){if(end-bitblt_start>=DEMO9_TIMER_HZ){app_bitblt_phase=2;bitblt_start=end;}return BLT_OK;}
 ++app_bitblt_frames;bitblt_fill_sum+=app_bitblt_last_fill_ticks;
 bitblt_copy_sum+=app_bitblt_last_copy_ticks;bitblt_render_sum+=app_bitblt_last_render_ticks;
 if(end-bitblt_start>=10*DEMO9_TIMER_HZ){
  app_bitblt_results[app_bitblt_test][demo9_load_index(app_bitblt_side)][bitblt_result_mode(app_bitblt_mode)]=
    (BitbltTestResult){bitblt_fill_sum,bitblt_copy_sum,bitblt_render_sum,end-bitblt_start,app_bitblt_frames,1};
  bitblt_fill_sum=bitblt_copy_sum=bitblt_render_sum=0;app_bitblt_frames=0;bitblt_start=end;
 }
 return BLT_OK;
}

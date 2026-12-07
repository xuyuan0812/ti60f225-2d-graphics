#include "target_focus.h"
#include "../unit11/src/target_global_alpha.h"
#include "../unit11/src/advanced_cpu.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
/* Separate from replay024..025, Showcase026..028, laser spans028..029c,
 * and the worst-case laser exception end02bc0040. Retire before arena wrap. */
#define ALPHA_ARENA_BASE UINT32_C(0x02c00000)
#define ALPHA_ARENA_BYTES UINT32_C(0x00300000)
_Static_assert(ALPHA_ARENA_BASE>=BLT_ASSET_BASE&&ALPHA_ARENA_BASE+ALPHA_ARENA_BYTES<=BLT_GRAPHICS_END,"Alpha reservation");
typedef struct {const uint16_t *source;uint16_t *pixels;unsigned width,height;} AlphaTexture;
static struct {
 demo9_app_t *app;uint32_t frame,used,start_jobs,start_done,start_cpu,start_other;
 unsigned textures,solids;bool active;
 AlphaTexture texture[16];struct {uint16_t color,*pixels;} solid[8];
} alpha_state;
static bool alpha_hw=true;
volatile uint32_t target_focus_trial_state=TARGET_FOCUS_HW;
volatile blt_result_t target_focus_trial_result=BLT_OK;
volatile uint32_t target_alpha_cpu_pixels,target_alpha_other;
volatile uint32_t target_alpha_last_hw_jobs,target_alpha_last_hw_done;
volatile uint32_t target_alpha_last_cpu_pixels,target_alpha_last_other;
volatile uint32_t target_alpha_hw_sprite_jobs,target_alpha_hw_overlay_jobs,target_alpha_hw_solid_jobs;
static blt_result_t alpha_fault(blt_result_t rc)
{
 target_focus_trial_result=rc;target_focus_trial_state=TARGET_FOCUS_FAILED;
 if(alpha_state.app&&alpha_state.app->display)alpha_state.app->display->frozen=true;
 return rc;
}
bool target_focus_enabled(void){return alpha_hw;}
void target_alpha_unsupported(void){++target_alpha_other;}
blt_result_t target_focus_preflight(demo9_app_t *app,volatile uint16_t *stage,TargetGameAdv *player,const TargetFocusPolicy *policy)
{(void)stage;(void)player;return !app||!app->display||!policy?BLT_ERR_NULL:BLT_OK;}
blt_result_t target_focus_configure(demo9_app_t *app,volatile uint16_t *stage,TargetGameAdv *player,const TargetFocusPolicy *policy)
{
 blt_result_t rc=target_focus_preflight(app,stage,player,policy);if(rc!=BLT_OK)return rc;
 alpha_state.app=app;
 if((blt_driver_caps()&(BLT_CAP_ALPHA|BLT_CAP_COLORKEY))!=(BLT_CAP_ALPHA|BLT_CAP_COLORKEY)){
  alpha_hw=false;target_focus_trial_state=TARGET_FOCUS_REFUSED;
 }return BLT_OK;
}
blt_result_t target_focus_try_key0(demo9_app_t *app,volatile uint16_t *stage,TargetGameAdv *player)
{
 (void)stage;(void)player;if(!app||!app->display)return BLT_ERR_NULL;
 if(!blt_demo_queue_quiescent())return BLT_ERR_BUSY;
 if(!alpha_hw&&(blt_driver_caps()&(BLT_CAP_ALPHA|BLT_CAP_COLORKEY))!=(BLT_CAP_ALPHA|BLT_CAP_COLORKEY)){
  target_focus_trial_state=TARGET_FOCUS_REFUSED;return BLT_ERR_UNSUPPORTED;
 }
 alpha_state.app=app;alpha_hw=!alpha_hw;
 target_focus_trial_state=alpha_hw?TARGET_FOCUS_HW:TARGET_FOCUS_CPU;target_focus_trial_result=BLT_OK;
 target_alpha_last_hw_jobs=target_alpha_last_hw_done=target_alpha_last_cpu_pixels=target_alpha_last_other=0;
 return BLT_OK;
}
blt_result_t target_alpha_frame_begin(uint32_t frame)
{
 if(!alpha_state.app||alpha_state.active)return BLT_ERR_BUSY;
 if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
 alpha_state.frame=frame;alpha_state.used=alpha_state.textures=alpha_state.solids=0;
 alpha_state.start_jobs=blt_queue_alpha_jobs;alpha_state.start_done=blt_queue_alpha_done;
 alpha_state.start_cpu=target_alpha_cpu_pixels;alpha_state.start_other=target_alpha_other;
 alpha_state.active=true;return BLT_OK;
}
void target_alpha_frame_end(blt_result_t rc)
{
 if(!alpha_state.active)return;
 if(rc==BLT_OK){
  target_alpha_last_hw_jobs=blt_queue_alpha_jobs-alpha_state.start_jobs;
  target_alpha_last_hw_done=blt_queue_alpha_done-alpha_state.start_done;
  target_alpha_last_cpu_pixels=target_alpha_cpu_pixels-alpha_state.start_cpu;
  target_alpha_last_other=target_alpha_other-alpha_state.start_other;
 }else alpha_fault(rc);
 alpha_state.active=false;
}
static uint8_t *alpha_arena(void)
{
#ifdef __riscv
 return (uint8_t *)(uintptr_t)ALPHA_ARENA_BASE;
#else
 static uint8_t *arena;if(!arena)arena=malloc(ALPHA_ARENA_BYTES);return arena;
#endif
}
static blt_result_t alpha_allocate(const blt_demo_backend_t *backend,unsigned bytes,uint16_t **out)
{
 if(bytes>ALPHA_ARENA_BYTES)return BLT_ERR_RANGE;
 unsigned begin=(alpha_state.used+31u)&~31u;
 if(begin>ALPHA_ARENA_BYTES-bytes){
  blt_result_t rc=blt_demo_queue_drain(backend);if(rc!=BLT_OK)return rc;
  begin=0;alpha_state.textures=alpha_state.solids=0;
 }
 uint8_t *arena=alpha_arena();if(!arena)return BLT_ERR_HW;
 *out=(uint16_t *)(void *)(arena+begin);alpha_state.used=begin+bytes;return BLT_OK;
}
static blt_result_t alpha_destination(uint32_t dest,uint16_t width,uint16_t height,uint16_t **pixels)
{
 if(!alpha_state.active)return BLT_ERR_BUSY;
 if(dest<alpha_state.frame||(uint64_t)dest+2u*((uint64_t)(height-1u)*640u+width)>
    (uint64_t)alpha_state.frame+640u*480u*2u)return BLT_ERR_RANGE;
 return blt_demo_cpu_resolve_write((blt_demo_cpu_backend_t *)alpha_state.app->cpu.ctx,dest,640,width,height,pixels);
}
static blt_result_t alpha_emit(const blt_demo_backend_t *backend,uint32_t dest,const uint16_t *source,
 uint16_t stride,uint16_t width,uint16_t height,uint16_t key,uint8_t alpha,bool keyed)
{return blt_demo_queue_alpha(backend,dest,640,source,stride,width,height,key,alpha,keyed);}
static blt_result_t alpha_cpu_begin(const blt_demo_backend_t *backend)
{blt_result_t rc=blt_demo_queue_drain(backend);if(rc!=BLT_OK)return rc;demo9_from_device();return BLT_OK;}
blt_result_t target_alpha_sprite(const blt_demo_backend_t *backend,uint32_t dest,const uint16_t *source,
 uint16_t sw,uint16_t sh,uint16_t sx,uint16_t sy,uint16_t width,uint16_t height,uint16_t key,uint8_t alpha,bool stable)
{
 if(!alpha)return BLT_OK;
 if(!source||!sw||!sh||!width||!height||sx+width>sw||sy+height>sh)return BLT_ERR_GEOMETRY;
 uint16_t *pixels;blt_result_t rc=alpha_destination(dest,width,height,&pixels);if(rc!=BLT_OK)return rc;
 if(!alpha_hw){
  rc=alpha_cpu_begin(backend);if(rc!=BLT_OK)return rc;unsigned count=0;
  for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
   uint16_t s=source[(sy+y)*sw+sx+x];if(s==key)continue;
   unsigned i=y*640u+x;pixels[i]=alpha==255?s:adv_blend565(s,pixels[i],alpha);count+=alpha!=255;
  }
  target_alpha_cpu_pixels+=count;demo9_to_device();return BLT_OK;
 }
 uint16_t *captured=NULL;
 if(stable)for(unsigned i=0;i<alpha_state.textures;i++){
  AlphaTexture *t=alpha_state.texture+i;
  if(t->source==source&&t->width==sw&&t->height==sh){captured=t->pixels;break;}
 }
 if(!captured){
  rc=alpha_allocate(backend,(unsigned)sw*sh*2u,&captured);if(rc!=BLT_OK)return rc;
  memcpy(captured,source,(size_t)sw*sh*2u);
  if(stable&&alpha_state.textures<16)alpha_state.texture[alpha_state.textures++]=(AlphaTexture){source,captured,sw,sh};
 }
 rc=alpha_emit(backend,dest,captured+(unsigned)sy*sw+sx,sw,width,height,key,alpha,true);
 if(rc==BLT_OK&&alpha<255)++target_alpha_hw_sprite_jobs;return rc;
}
static uint16_t alpha_color(const uint8_t *p)
{return (uint16_t)((p[0]>>3)<<11|(p[1]>>2)<<5|(p[2]>>3));}
blt_result_t target_alpha_overlay2(const blt_demo_backend_t *backend,uint32_t dest,uint16_t stride,
 const uint8_t *rgba0,const uint8_t *rgba1,uint16_t sw,uint16_t sh,uint16_t sx,uint16_t sy,uint16_t width,uint16_t height)
{
 if(stride!=640||!sw||!sh||!width||!height||sx+width>sw||sy+height>sh)return BLT_ERR_GEOMETRY;
 uint16_t *pixels;blt_result_t rc=alpha_destination(dest,width,height,&pixels);if(rc!=BLT_OK)return rc;
 const uint8_t *layers[2]={rgba0,rgba1};
 if(!alpha_hw){
  rc=alpha_cpu_begin(backend);if(rc!=BLT_OK)return rc;unsigned count=0;
  for(unsigned layer=0;layer<2;layer++)if(layers[layer]){
   for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
    const uint8_t *p=layers[layer]+4u*((sy+y)*sw+sx+x);unsigned a=p[3];if(!a)continue;
    unsigned i=y*640u+x;uint16_t color=alpha_color(p);
    pixels[i]=a==255?color:adv_blend565(color,pixels[i],(uint8_t)a);count+=a!=255;
   }
  }
  target_alpha_cpu_pixels+=count;demo9_to_device();return BLT_OK;
 }
 const blt_demo_backend_t *draw=backend;bool local=false;uint32_t before_jobs=blt_queue_alpha_jobs;
 if(!blt_demo_queue_backend(draw)){
  rc=blt_demo_queue_begin(&alpha_state.app->cpu,alpha_state.frame,&draw);if(rc!=BLT_OK)return rc;local=true;
 }
 for(unsigned layer=0;layer<2&&rc==BLT_OK;layer++)if(layers[layer]){
  uint16_t *colors;rc=alpha_allocate(draw,(unsigned)sw*sh*2u,&colors);if(rc!=BLT_OK)break;
  for(unsigned i=0;i<(unsigned)sw*sh;i++)colors[i]=alpha_color(layers[layer]+i*4u);
  for(unsigned y=0;y<height&&rc==BLT_OK;y++)for(unsigned x=0;x<width;){
   unsigned i=(sy+y)*sw+sx+x,a=layers[layer][i*4u+3u],first=x++;if(!a)continue;
   while(x<width&&layers[layer][4u*((sy+y)*sw+sx+x)+3u]==a)++x;
   rc=alpha_emit(draw,dest+2u*(y*640u+first),colors+i,sw,(uint16_t)(x-first),1,0,(uint8_t)a,false);
   if(rc!=BLT_OK)break;
  }
 }
 if(local){blt_result_t end=blt_demo_queue_finish(false);if(rc==BLT_OK)rc=end;demo9_from_device();}
 if(rc==BLT_OK)target_alpha_hw_overlay_jobs+=blt_queue_alpha_jobs-before_jobs;
 return rc;
}
static blt_result_t alpha_solid(void *context,uint32_t dest,uint16_t stride,uint16_t width,uint16_t height,uint16_t color,uint32_t polls)
{
 (void)polls;TargetAlphaSolid *s=context;if(stride!=640||width>640)return BLT_ERR_GEOMETRY;if(!s->alpha)return BLT_OK;
 uint16_t *pixels;blt_result_t rc=alpha_destination(dest,width,height,&pixels);if(rc!=BLT_OK)return rc;
 if(!alpha_hw){
  rc=alpha_cpu_begin(s->backend);if(rc!=BLT_OK)return rc;
  for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
   unsigned i=y*640u+x;pixels[i]=s->alpha==255?color:adv_blend565(color,pixels[i],s->alpha);
  }
  if(s->alpha<255)target_alpha_cpu_pixels+=(unsigned)width*height;demo9_to_device();return BLT_OK;
 }
 uint16_t *row=NULL;for(unsigned i=0;i<alpha_state.solids;i++)if(alpha_state.solid[i].color==color)row=alpha_state.solid[i].pixels;
 if(!row){
  rc=alpha_allocate(s->backend,1280,&row);if(rc!=BLT_OK)return rc;for(unsigned i=0;i<640;i++)row[i]=color;
  if(alpha_state.solids<8){alpha_state.solid[alpha_state.solids].color=color;alpha_state.solid[alpha_state.solids++].pixels=row;}
 }
 for(unsigned y=0;y<height;y++){
  rc=alpha_emit(s->backend,dest+2u*y*640u,row,640,width,1,0,s->alpha,false);if(rc!=BLT_OK)return rc;
 }if(s->alpha<255)target_alpha_hw_solid_jobs+=height;return BLT_OK;
}
void target_alpha_solid_backend(const blt_demo_backend_t *backend,uint8_t alpha,TargetAlphaSolid *context,blt_demo_backend_t *out)
{*context=(TargetAlphaSolid){backend,alpha};*out=(blt_demo_backend_t){alpha_solid,NULL,context};}
blt_result_t target_marker_draw_focus_selected(const blt_demo_backend_t *cpu,uint32_t frame,const TargetMarkerTables *tables,const TargetMarkerView *view)
{
 uint8_t focus[TARGET_MARKER_BYTES],hurt[TARGET_MARKER_BYTES];int left,top;if(!cpu||!view)return BLT_ERR_NULL;
 if(!isfinite(view->x)||!isfinite(view->y))return BLT_ERR_UNSUPPORTED;
 if(view->x< -17||view->x>401||view->y< -17||view->y>465)return BLT_OK;
 blt_result_t rc=target_marker_layers(tables,view,focus,hurt,&left,&top);if(rc!=BLT_OK)return rc;
 int l=left<0?0:left,r=left+17>384?384:left+17,t=top<0?0:top,b=top+17>448?448:top+17;if(l>=r||t>=b)return BLT_OK;
 if(frame!=alpha_state.frame)return BLT_ERR_RANGE;
 return target_alpha_overlay2(cpu,frame+2u*((unsigned)(t+16)*640u+(unsigned)(l+128)),640,
  focus,hurt,17,17,(uint16_t)(l-left),(uint16_t)(t-top),(uint16_t)(r-l),(uint16_t)(b-t));
}

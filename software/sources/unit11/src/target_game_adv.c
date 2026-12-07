/* Opt-in exact ColorKey only. RGBA8 overlay and global565 alpha are NOT equal. */
#include "target_game_adv.h"
#include <stdint.h>
static int aliases(uintptr_t a,uint64_t an,uintptr_t b,uint64_t bn)
{return a>=b?(uint64_t)(a-b)<bn:(uint64_t)(b-a)<an;}
static blt_result_t health(demo9_app_t *app,uint32_t frame)
{
 if(!app||!app->display)return BLT_ERR_NULL;
 demo9_display_t *d=app->display;blt_mmio_t *m=&d->buffers.mmio;
 if(!m->read||!m->write||d->frozen||!d->buffers.initialized||d->buffers.flip_pending)return BLT_ERR_BUSY;
 if(!demo9_ddr_ready())return BLT_ERR_BUSY;
 if(frame!=d->buffers.back_addr||frame==d->buffers.front_addr||
    !((frame==DEMO9_FRAME_A&&d->buffers.front_addr==DEMO9_FRAME_B)||
      (frame==DEMO9_FRAME_B&&d->buffers.front_addr==DEMO9_FRAME_A)))return BLT_ERR_RANGE;
 if(m->read(m->ctx,BLT_REG_ID)!=BLT_ID_V1)return BLT_ERR_BAD_ID;
 if(m->read(m->ctx,BLT_REG_CAPS)!=0x1fu)return BLT_ERR_UNSUPPORTED;
 if(m->read(m->ctx,BLT_REG_DISP_CTRL)!=BLT_DISP_ENABLE||
    (m->read(m->ctx,BLT_REG_DISP_STATUS)&(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID|BLT_DISP_PENDING|BLT_DISP_ERROR|BLT_DISP_UNDERFLOW))!=(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID)||
    m->read(m->ctx,BLT_REG_DISP_ACTIVE_ADDR)!=d->buffers.front_addr||
    m->read(m->ctx,BLT_REG_DISP_ERROR_CODE)||m->read(m->ctx,BLT_REG_ERROR_CODE)||
    (m->read(m->ctx,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR)))return BLT_ERR_DISPLAY;
 return BLT_OK;
}
static blt_result_t freeze(TargetGameAdv *a,blt_result_t rc)
{if(a){a->last_error=rc;if(a->app&&a->app->display)a->app->display->frozen=true;}return BLT_ERR_HW;}
blt_result_t target_game_adv_init(TargetGameAdv *a,demo9_app_t *app,
 volatile uint16_t *stage,uint32_t address,uint32_t bytes,
 TargetGameAdvCache cache_policy,bool exclusive_reservation)
{
 if(!a||!app||!app->display||!stage)return BLT_ERR_NULL;
 if(a->enabled||a->busy||a->app)return BLT_ERR_BUSY;
 if(!exclusive_reservation)return BLT_ERR_UNSUPPORTED;
#ifdef __riscv
 if(cache_policy!=TARGET_ADV_CACHE_WRITETHROUGH_OR_UNCACHED)return BLT_ERR_UNSUPPORTED;
#else
 if(cache_policy!=TARGET_ADV_CACHE_HOST_MODEL)return BLT_ERR_UNSUPPORTED;
#endif
 if(address!=TARGET_GAME_ADV_STAGE||bytes!=TARGET_GAME_ADV_BYTES||((uintptr_t)stage&1u))return BLT_ERR_RANGE;
#ifdef __riscv
 if((uintptr_t)stage!=(uintptr_t)address)return BLT_ERR_RANGE;
#endif
 if(!app->cpu_map.region_count||app->cpu_map.region_count>BLT_DEMO_CPU_MAX_REGIONS)return BLT_ERR_GEOMETRY;
 for(unsigned i=0;i<app->cpu_map.region_count;i++){
  const blt_demo_cpu_region_t *r=&app->cpu_map.regions[i];
  if(aliases(address,bytes,r->base_addr,(uint64_t)r->pixel_count*2u))return BLT_ERR_OVERLAP;
  if(aliases((uintptr_t)stage,bytes,(uintptr_t)r->pixels,(uint64_t)r->pixel_count*2u))return BLT_ERR_OVERLAP;
 }
 if(aliases((uintptr_t)stage,bytes,(uintptr_t)target_player_art.pixels,2048))return BLT_ERR_OVERLAP;
 blt_result_t rc=health(app,app->display->buffers.back_addr);
 if(rc!=BLT_OK)return rc; /* no pixel/MMIO writes: caller explicitly keeps CPU baseline */
 rc=blt_driver_init_caps(&app->display->buffers.mmio,0x1fu);if(rc!=BLT_OK)return rc;
 a->app=app;a->stage_cpu=stage;a->enabled=true;return BLT_OK;
}
blt_result_t target_game_adv_frame(TargetGameAdv *a,demo9_app_t *app,uint32_t frame)
{
 if(!a||!a->enabled)return BLT_OK; /* explicit unselected CPU path */
 if(a->app!=app||a->busy)return freeze(a,BLT_ERR_BUSY);
 blt_result_t rc=health(app,frame);return rc==BLT_OK?rc:freeze(a,rc);
}
static int nearest_even(double v)
{int n=(int)v;double f=v-n;if(f>0.5||(f==0.5&&n%2))++n;else if(f< -0.5||(f== -0.5&&n%2))--n;return n;}
blt_result_t target_game_adv_sprite(TargetGameAdv *a,const blt_demo_backend_t *cpu,
 uint32_t frame,const target_game_sprite_t *s,float x,float y)
{
 if(!a||!a->enabled){if(a)++a->fallbacks;return target_game_sprite(cpu,frame,s,x,y);}
 blt_result_t rc=target_game_adv_frame(a,a->app,frame);if(rc!=BLT_OK)return rc;
 if(s!=&target_player_art){++a->fallbacks;return target_game_sprite(cpu,frame,s,x,y);}
 if(!cpu||!s->pixels)return freeze(a,BLT_ERR_NULL);
 if(cpu!=&a->app->cpu)return freeze(a,BLT_ERR_UNSUPPORTED);
 if(s->width!=32||s->height!=32||s->pivot_x!=16||s->pivot_y!=16)return freeze(a,BLT_ERR_GEOMETRY);
 if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return BLT_OK;
 int left=nearest_even((double)x-s->pivot_x),top=nearest_even((double)y-s->pivot_y);
 int l=left<0?0:left,t=top<0?0:top,r=left+32,b=top+32;
 if(r>384)r=384;
 if(b>448)b=448;
 if(l>=r||t>=b)return BLT_OK;
 uint32_t src=TARGET_GAME_ADV_STAGE+2u*((uint32_t)(t-top)*32u+(uint32_t)(l-left));
 uint32_t dst=frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128));
 /* All refusal/fallback decisions precede staging; thereafter no CPU retry. */
 a->busy=true;
 for(unsigned i=0;i<1024;i++)a->stage_cpu[i]=s->pixels[i];
 demo9_to_device();uint64_t start=demo9_ticks();
 rc=blt_driver_colorkey(src,32,dst,640,(uint16_t)(r-l),(uint16_t)(b-t),0xf81fu,1);
 rc=demo9_finish_task(a->app->display,rc,start); /* waits, validates DONE, invalidates before CPU resumes */
 if(rc!=BLT_OK)return freeze(a,rc); /* busy retained: staging cannot be recycled after uncertain task */
 rc=health(a->app,frame);if(rc!=BLT_OK)return freeze(a,rc);
 a->busy=false;++a->completed;return BLT_OK;
}

#include "target_game_clear.h"
/* Kept private: callers cannot substitute a generic hardware sprite backend. */
extern blt_result_t target_game_render_combined_selected(demo9_app_t *,const UiShell *,const UiGameAdapter *,bool,TargetGameAdv *);
volatile uint32_t target_render_fps_x10;
static uint64_t render_window,render_ticks;
static uint32_t render_frames;
static void render_meter(uint64_t begin,uint64_t end){
 if(!render_window)render_window=begin;
 render_ticks+=end-begin;++render_frames;
 if(end-render_window>=UINT64_C(100000000)){
  target_render_fps_x10=render_ticks?(uint32_t)((UINT64_C(1000000000)*render_frames+render_ticks/2)/render_ticks):0;
  render_window=end;render_ticks=0;render_frames=0;
 }
}
static blt_result_t freeze(TargetGameClear *c,demo9_app_t *app,blt_result_t rc)
{if(c)c->last_error=rc;if(app&&app->display)app->display->frozen=true;return rc;}
static blt_result_t health(demo9_app_t *app)
{
 if(!app||!app->display)return BLT_ERR_NULL;
 demo9_display_t *d=app->display;blt_mmio_t *m=&d->buffers.mmio;
 if(!m->read||!m->write||!app->hardware.fill||app->hardware.ctx!=app)return BLT_ERR_NULL;
 if(d->frozen||!d->buffers.initialized||d->buffers.flip_pending)return BLT_ERR_BUSY;
 uint32_t back=d->buffers.back_addr,front=d->buffers.front_addr;
 if(!((back==DEMO9_FRAME_A&&front==DEMO9_FRAME_B)||(back==DEMO9_FRAME_B&&front==DEMO9_FRAME_A)))return BLT_ERR_RANGE;
 if(m->read(m->ctx,BLT_REG_ID)!=BLT_ID_V1)return BLT_ERR_BAD_ID;
 uint32_t caps=m->read(m->ctx,BLT_REG_CAPS);
 if(caps!=0x13u&&caps!=0x1fu)return BLT_ERR_UNSUPPORTED;
 if(m->read(m->ctx,BLT_REG_DISP_CTRL)!=BLT_DISP_ENABLE||
    (m->read(m->ctx,BLT_REG_DISP_STATUS)&(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID|BLT_DISP_PENDING|BLT_DISP_ERROR|BLT_DISP_UNDERFLOW))!=(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID)||
    m->read(m->ctx,BLT_REG_DISP_ACTIVE_ADDR)!=front||
    m->read(m->ctx,BLT_REG_DISP_ERROR_CODE)||m->read(m->ctx,BLT_REG_ERROR_CODE))return BLT_ERR_DISPLAY;
 return demo9_frame_begin(d,back);
}
blt_result_t target_game_clear_configure(TargetGameClear *c,demo9_app_t *app,const TargetGameClearPolicy *p)
{
 if(!c||!app||!p)return BLT_ERR_NULL;
 if(c->app||c->enabled||c->busy)return BLT_ERR_BUSY;
 if(!p->physical_ddr_qualified||!p->cpu_dma_visibility_qualified||!p->frame_exclusive_qualified||p->cache_policy==TARGET_CLEAR_CACHE_UNKNOWN)return BLT_OK;
#ifdef __riscv
 if(p->cache_policy!=TARGET_CLEAR_CACHE_WRITETHROUGH_OR_UNCACHED)return BLT_ERR_UNSUPPORTED;
#else
 if(p->cache_policy!=TARGET_CLEAR_CACHE_HOST_MODEL)return BLT_ERR_UNSUPPORTED;
#endif
 blt_result_t rc=health(app);if(rc!=BLT_OK)return rc;
 rc=blt_driver_init_caps(&app->display->buffers.mmio,0x13u);if(rc!=BLT_OK)return rc;
 c->app=app;c->enabled=true;return BLT_OK;
}
blt_result_t target_game_clear_render_present_advanced(TargetGameClear *c,demo9_app_t *app,const UiShell *u,const UiGameAdapter *a,TargetGameAdv *advanced)
{
 if(!c||!app||!app->display)return BLT_ERR_NULL;
 if(c->busy||app->display->frozen)return freeze(c,app,BLT_ERR_BUSY);
 if(c->enabled){
  if(c->app!=app)return freeze(c,app,BLT_ERR_BUSY);
  blt_result_t rc=health(app);if(rc!=BLT_OK)return freeze(c,app,rc);
 }
 /* Retain busy on ANY error: no submitted-task retry/CPU fallback/present. */
 c->busy=true;
 uint64_t render_begin=demo9_ticks();
 blt_result_t rc=target_game_render_combined_selected(app,u,a,c->enabled,advanced);
 if(rc==BLT_OK)render_meter(render_begin,demo9_ticks());
 if(rc!=BLT_OK)return freeze(c,app,rc);
 rc=demo9_display_present(app->display);
 if(rc!=BLT_OK)return freeze(c,app,rc);
 c->busy=false;++c->completed;return BLT_OK;
}

/* Retain the accepted standalone CFL2 entry and disabled sprite behavior. */
blt_result_t target_game_clear_render_present(TargetGameClear *c,demo9_app_t *app,const UiShell *u,const UiGameAdapter *a)
{return target_game_clear_render_present_advanced(c,app,u,a,NULL);}

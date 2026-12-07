#include "target_advanced_demo.h"
#include "advanced_cpu.h"
#include "target_game_sprite.h"
#define LP_INIT() ((void)0)
#include "target_hud_integer.h"
#include <string.h>
static struct {demo9_app_t *app;TargetAdvancedPolicy policy;TargetAdvancedSnapshot s;bool active,busy;uint64_t serial;} page;
const TargetAdvancedSnapshot *target_advanced_snapshot(void){return &page.s;}
blt_result_t target_advanced_configure(demo9_app_t *app,const TargetAdvancedPolicy *p){
 if(!app||!app->display||!p)return BLT_ERR_NULL;
 if(page.app||page.active||page.busy)return BLT_ERR_BUSY;
 page.app=app;page.policy=*p;return BLT_OK;
}
void target_advanced_prepare(int active,uint64_t serial){
 if(active&&(!page.active||page.serial!=serial)){bool keep_hw=page.active&&page.s.selected_hw;memset(&page.s,0,sizeof page.s);page.s.selected_hw=keep_hw;page.serial=serial;LP_INIT();}
 page.active=active!=0;page.s.used_hw=false;
}
static int overlaps(uintptr_t a,size_t an,uintptr_t b,size_t bn){return a>=b?a-b<bn:b-a<an;}
static blt_result_t maps(demo9_app_t *a,uint16_t **dst,const uint16_t **src){
 const uint32_t bases[3]={DEMO9_FRAME_A,DEMO9_FRAME_B,DEMO9_ASSET_BASE};
 const uint32_t sizes[3]={640u*480u,640u*480u,1024u};
 if(a->cpu_map.region_count!=3)return BLT_ERR_UNSUPPORTED;
 for(unsigned i=0;i<3;i++){
  const blt_demo_cpu_region_t*r=&a->cpu_map.regions[i];size_t bytes=(size_t)sizes[i]*2u;
  if(r->base_addr!=bases[i]||r->pixel_count!=sizes[i]||!r->pixels||((uintptr_t)r->pixels&1u))return BLT_ERR_RANGE;
  if(bytes>UINTPTR_MAX-(uintptr_t)r->pixels)return BLT_ERR_RANGE;
#ifdef __riscv
  if((uintptr_t)r->pixels!=(uintptr_t)bases[i])return BLT_ERR_RANGE;
#endif
  for(unsigned j=0;j<i;j++)if(overlaps((uintptr_t)r->pixels,bytes,(uintptr_t)a->cpu_map.regions[j].pixels,(size_t)sizes[j]*2u))return BLT_ERR_OVERLAP;
 }
 if(a->frame!=DEMO9_FRAME_A&&a->frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
 *dst=a->cpu_map.regions[a->frame==DEMO9_FRAME_B].pixels;*src=a->cpu_map.regions[2].pixels;return BLT_OK;
}
static blt_result_t qualified(demo9_app_t*a){
 if(a!=page.app||!page.policy.ddr||!page.policy.visibility||!page.policy.exclusive_frames||!page.policy.immutable_assets)return BLT_ERR_UNSUPPORTED;
#ifdef __riscv
 if(page.policy.cache!=ADV_CACHE_TARGET)return BLT_ERR_UNSUPPORTED;
#else
 if(page.policy.cache!=ADV_CACHE_MODEL)return BLT_ERR_UNSUPPORTED;
#endif
 blt_mmio_t*m=&a->display->buffers.mmio;
 if(!blt_driver_bound_to(m))return BLT_ERR_UNSUPPORTED;
 if(blt_driver_id()!=BLT_ID_V1||(blt_driver_caps()&0x1fu)!=0x1fu)return BLT_ERR_UNSUPPORTED;
 if(!demo9_ddr_ready())return BLT_ERR_BUSY;
 if(m->read(m->ctx,BLT_REG_ID)!=BLT_ID_V1||(m->read(m->ctx,BLT_REG_CAPS)&0x1fu)!=0x1fu)return BLT_ERR_UNSUPPORTED;
 if(m->read(m->ctx,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR))return BLT_ERR_BUSY;
 if(m->read(m->ctx,BLT_REG_ERROR_CODE))return BLT_ERR_HW;
 return demo9_frame_begin(a->display,a->display->buffers.back_addr);
}
blt_result_t target_advanced_toggle(demo9_app_t*a){
 if(!page.active||a!=page.app||page.busy||!a||!a->display)return BLT_ERR_BUSY;
 blt_result_t rc=demo9_frame_begin(a->display,a->display->buffers.back_addr);if(rc)return rc;
 if(!page.s.selected_hw){rc=qualified(a);if(rc){page.s.rejected=1;page.s.error=rc;return rc;}}
 page.s.selected_hw=!page.s.selected_hw;page.s.rejected=0;page.s.error=BLT_OK;page.s.start_writes=page.s.done=page.s.cpu_ops=0;LP_INIT();return BLT_OK;
}
static void text_add(TargetHudWriter*w,const char*s){while(*s)target_hud_put(w,*s++);}
static void number_add(TargetHudWriter*w,unsigned v){char b[11];target_hud_decimal(b,sizeof b,"",v,0);text_add(w,b);}
static void finish_text(TargetHudWriter*w){if(w->cap)w->dst[w->used<w->cap?w->used:w->cap-1]=0;}
static blt_result_t label(demo9_app_t*a,unsigned x,unsigned y,const char*t,uint16_t c){return blt_text_draw(&a->cpu,a->frame,640,x,y,t,c,1,1);}
#define TRY(x) do{blt_result_t adv_result_=(x);if(adv_result_){page.s.error=adv_result_;return adv_result_;}}while(0)
blt_result_t target_advanced_render(demo9_app_t*a){
 static const char*names[8]={"COPY","COLORKEY","ALPHA 0","ALPHA 128","ALPHA 255","KEY ALPHA 0","KEY ALPHA 128","KEY ALPHA 255"};
 static const uint8_t alphas[8]={255,255,0,128,255,0,128,255};
 static const uint8_t modes[8]={ADV_COPY,ADV_KEY,ADV_ALPHA,ADV_ALPHA,ADV_ALPHA,ADV_KEY_ALPHA,ADV_KEY_ALPHA,ADV_KEY_ALPHA};
 uint16_t*dst;const uint16_t*src;
 if(!a||a!=page.app||!page.active||page.busy)return BLT_ERR_BUSY;
 TRY(demo9_frame_begin(a->display,a->frame));TRY(maps(a,&dst,&src));
 if(page.s.selected_hw)TRY(qualified(a));
 page.busy=true;page.s.used_hw=false;
 /* All structural/qualification rejection precedes any background write. */
 TRY(a->cpu.fill(a->cpu.ctx,a->frame,640,640,480,0x1082,1));
 for(unsigned panel=0;panel<8;panel++){
  unsigned ox=24+(panel%4)*152,oy=100+(panel/4)*160;
  TRY(label(a,ox,oy,names[panel],0xffff));
  for(unsigned ty=0;ty<4;ty++)for(unsigned tx=0;tx<4;tx++){
   uint32_t address=a->frame+2u*((oy+24+ty*8)*640+ox+32+tx*8);
   TRY(a->cpu.fill(a->cpu.ctx,address,640,8,8,(tx^ty)&1?0x001fu:0xffe0u,1));
  }
  for(unsigned tile=0;tile<4;tile++){
   size_t offset=(oy+24+(tile/2)*16)*640+ox+32+(tile%2)*16;
   if(!page.s.selected_hw){
    AdvRc r=adv_cpu_rect(dst,640u*480u,offset,640,src,1024,0,16,16,16,(AdvOp)modes[panel],0xffff,alphas[panel]);
    if(r){page.s.error=BLT_ERR_GEOMETRY;return BLT_ERR_GEOMETRY;}++page.s.cpu_ops;
   }else{
    TRY(demo9_frame_begin(a->display,a->frame));demo9_to_device();
    uint32_t before=blt_driver_start_writes();uint64_t start=demo9_ticks();blt_result_t r;
    uint32_t d=a->frame+(uint32_t)(offset*2);
    if(modes[panel]==ADV_COPY)r=blt_driver_copy(DEMO9_ASSET_BASE,16,d,640,16,16,1);
    else if(modes[panel]==ADV_KEY)r=blt_driver_colorkey(DEMO9_ASSET_BASE,16,d,640,16,16,0xffff,1);
    else if(modes[panel]==ADV_ALPHA)r=blt_driver_alpha(DEMO9_ASSET_BASE,16,d,640,16,16,alphas[panel],1);
    else r=blt_driver_key_alpha(DEMO9_ASSET_BASE,16,d,640,16,16,0xffff,alphas[panel],1);
    /* Single foreground owner; modulo delta, START write not acceptance. */
    page.s.start_writes+=blt_driver_start_writes()-before;
    TRY(demo9_finish_task(a->display,r,start));++page.s.done;
   }
  }
 }
 page.s.used_hw=page.s.selected_hw;
 TRY(label(a,8,4,page.s.selected_hw?"ALPHA COLORKEY  OPS HW":"ALPHA COLORKEY  OPS CPU REF",0xffff));
 TRY(label(a,8,16,"BG HUD CPU  FIXED SCENE  KEY0 CPU HW  BACK MENU",0x07ff));
 TRY(label(a,8,28,"TEST ALPHA FIXED  KEY1 GAME ONLY",0x07ff));
 TRY(label(a,8,40,page.s.rejected?"HW REFUSED STILL CPU":"MODE CHANGE STARTS NEW MEASUREMENT",0xfd20));
 char text[80];TargetHudWriter w={text,sizeof text,0};
 text_add(&w,"CPU OPS ");number_add(&w,(unsigned)page.s.cpu_ops);text_add(&w,"  START WRITES ");number_add(&w,(unsigned)page.s.start_writes);text_add(&w,"  DONE ");number_add(&w,(unsigned)page.s.done);finish_text(&w);TRY(label(a,8,52,text,0xffff));
#ifdef TARGET_LIVE_PERF_ENABLED
 target_live_perf_context(0,0,page.s.rejected,0);target_live_perf_bullets(0);target_live_perf_poll();
 TargetLivePerfSnapshot*v=&target_live_perf_snapshot;w.used=0;text_add(&w,"FPS ");
 if(v->state==LP_VALID){number_add(&w,(unsigned)(v->fps10/10));target_hud_put(&w,'.');number_add(&w,(unsigned)(v->fps10%10));}
 else text_add(&w,v->state==LP_STALE?"STALE":"UNMEASURED");
 text_add(&w,"  MAX GAP ");number_add(&w,(unsigned)(v->max_gap_ms10/10));target_hud_put(&w,'.');number_add(&w,(unsigned)(v->max_gap_ms10%10));text_add(&w," MS");finish_text(&w);TRY(label(a,8,64,text,0xffff));
#endif
 page.busy=false;return BLT_OK;
}

/* Dedicated immutable RGB565 asset in the driver's graphics window. CPU heap
 * starts at 0x04000000 and cannot be passed to the legacy Alpha command.
 * This reservation is above replay storage (0x02400000..0x02500000), below
 * laser scratch (0x02800000), and separate from the original debug assets. */
#define SHOW_ASSET UINT32_C(0x02600000)
#define SHOW_SIDE 256u
_Static_assert(SHOW_ASSET>=UINT32_C(0x02500000)&&
               SHOW_ASSET+SHOW_SIDE*SHOW_SIDE*2u<=UINT32_C(0x02800000),
               "Alpha presentation asset reservation");
static bool show_asset_ready;
static void show_asset_prepare(void)
{
 if(show_asset_ready)return;
 uint16_t *pixels=(uint16_t *)(uintptr_t)SHOW_ASSET;
 const target_game_sprite_t *art=&target_player_art;
 for(unsigned y=0;y<SHOW_SIDE;y++)for(unsigned x=0;x<SHOW_SIDE;x++){
  uint16_t color=0xf81f;
  if(x>=32&&x<224&&y>=32&&y<224)
   color=art->pixels[((y-32)*art->height/192u)*art->width+(x-32)*art->width/192u];
  pixels[y*SHOW_SIDE+x]=color;
 }
 demo9_to_device();show_asset_ready=true;
}

blt_result_t target_alpha_showcase_render(demo9_app_t*a,bool keyed,unsigned alpha,bool automatic)
{
 if(!a||a!=page.app||page.busy)return BLT_ERR_BUSY;
 if(alpha>255)return BLT_ERR_RANGE;
 blt_result_t rc=qualified(a);if(rc)return rc;
 page.busy=true;
#define SHOW_TRY(x) do{rc=(x);if(rc)goto done;}while(0)
 show_asset_prepare();
 SHOW_TRY(a->cpu.fill(a->cpu.ctx,a->frame,640,640,480,0x1082,1));
 SHOW_TRY(blt_text_draw(&a->cpu,a->frame,640,212,20,"COLORKEY AND ALPHA",0xffff,2,1));
 for(unsigned ty=0;ty<10;ty++)for(unsigned tx=0;tx<17;tx++){
  uint32_t address=a->frame+2u*((96+ty*32)*640+48+tx*32);
  SHOW_TRY(a->cpu.fill(a->cpu.ctx,address,640,32,ty==9?16:32,
                      (tx^ty)&1?0x4208:0xbdf7,1));
 }
 /* The driver owns this full 256x256 rectangle until finish_task confirms
  * completion. No CPU writes or new logical model enter that rectangle. */
 demo9_to_device();
 uint64_t start=demo9_ticks();
 uint32_t dest=a->frame+2u*(120u*640u+192u);
 rc=keyed?blt_driver_key_alpha(SHOW_ASSET,256,dest,640,256,256,0xf81f,(uint8_t)alpha,1):
          blt_driver_alpha(SHOW_ASSET,256,dest,640,256,256,(uint8_t)alpha,1);
 SHOW_TRY(demo9_finish_task(a->display,rc,start));
 SHOW_TRY(a->cpu.fill(a->cpu.ctx,a->frame+2u*(408u*640u+192u),640,256,8,0x4208,1));
 if(alpha)SHOW_TRY(a->cpu.fill(a->cpu.ctx,a->frame+2u*(408u*640u+192u),640,
                              (uint16_t)((alpha*256u+254u)/255u),8,0x07ff,1));
 SHOW_TRY(label(a,170,68,keyed?"COLORKEY ON   BACKGROUND REMOVED":"COLORKEY OFF  SOLID BACKGROUND",0x07ff));
 SHOW_TRY(label(a,164,432,"X COLORKEY  LEFT/RIGHT ALPHA  START AUTO  O BACK",0xffff));
 char text[48];TargetHudWriter w={text,sizeof text,0};
 text_add(&w,"ALPHA ");number_add(&w,alpha);text_add(&w,automatic?"   AUTO ON":"   AUTO OFF");finish_text(&w);
 SHOW_TRY(label(a,236,450,text,0x07ff));
done:
 page.busy=false;
 if(rc)page.s.error=rc;
 return rc;
#undef SHOW_TRY
}

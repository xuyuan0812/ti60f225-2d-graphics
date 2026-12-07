#include "target_game.h"
#include "../unit11/game/advanced_dev/d04/src/d13/engine/presentation_pacing.h"
#include "target_marker_raster.h"
#include "target_focus.h"
#include "../unit11/src/target_global_alpha.h"
#include "target_game_items.h"
/* Partial existing-art bridge; remaining diagnostic geometry is NOT hitboxes. */
#include "target_game_render.h"
#include "bullet_driver.h"
#include "target_game_adv.h"
#include "target_game_lasers.h"
#include "target_game_sprite.h"
#include "target_game_rotated_pool.h"
#include "invincible_shield.inc"
#include "campaign_stage2.h"
#include "campaign_stage3.h"
#include "campaign_stage4b.h"
#include "campaign_stage5.h"
#include "campaign_final.h"
#include "campaign_extra.h"
#include "campaign_lastword.h"
#include "target_hud_integer.h"
#include "bitblt_demo_backends.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "target_advanced_demo.h"
#include "../unit11/src/target_live_perf.inc"
#define ART_DEGREES (180.0/3.14159265358979323846264338327950288)
_Static_assert(RB_CAPACITY==TARGET_BULLET_GEOMETRY_SLOTS,"native geometry slot capacity");

#define TRY(expr) do { blt_result_t r_=(expr); if(r_!=BLT_OK)return r_; } while(0)
extern volatile uint64_t demo9_perf_present_service_ticks;
volatile uint64_t target_render_profile_ticks[10];
volatile uint32_t target_render_profile_calls;
#define RP_BEGIN uint64_t rp_stamp=demo9_ticks(),rp_service=demo9_perf_present_service_ticks
#define RP_TICK(i) do {uint64_t n_=demo9_ticks(),s_=demo9_perf_present_service_ticks; \
    target_render_profile_ticks[i]+=n_-rp_stamp-(s_-rp_service);rp_stamp=n_;rp_service=s_;}while(0)
typedef struct DamageKey DamageKey;
typedef struct { const blt_demo_backend_t *cpu; uint32_t frame; TargetGameAdv *advanced; const blt_demo_backend_t *background; bool retained; const DamageKey *prior; bool queued,queue_open; const blt_demo_backend_t *native_cpu; bool model_batch; unsigned enemy_count; bool enemy_sampling; } Paint;
struct DamageKey {
 const Game *game;uint32_t tick,status,perf_serial;int stage,state,selection,showcase,lastword;
  int blocked,neutral,lives,power,bombs,error_reason,invincible,attract,stage_wait,boss_wait,enemy_details;
  unsigned focus_trial,attract_remaining,stage_wait_remaining,boss_wait_remaining,enemy_page,stress_serial;
  bool attract_prompt_on;
};
typedef struct {void *owner;uint32_t frame,tiles[30][2];DamageKey key;int valid;} DamageFrame;
static DamageFrame damage_frames[2];
static int damage_recording;
volatile uint32_t target_retained_frames,target_unchanged_frames,target_restored_tiles;
static void record_damage(void *ctx,uint32_t addr,uint16_t stride,uint16_t w,uint16_t h)
{
 DamageFrame *d=ctx;
 if(!damage_recording||addr<d->frame||addr>=d->frame+640u*480u*2u)return;
 uint32_t offset=(addr-d->frame)/2u,left=offset%640u,top=offset/640u;
 if(stride!=640||left+w>640||top+h>480){
  for(unsigned y=0;y<30;y++){d->tiles[y][0]=UINT32_MAX;d->tiles[y][1]=255u;}return;
 }
  unsigned first=left/16u,last=(left+w-1u)/16u;
  uint32_t lo=UINT32_MAX<<(first%32u),hi=UINT32_MAX>>(31u-last%32u);
  if(first/32u==last/32u){
   uint32_t bits=lo&hi;
   for(unsigned y=top/16u;y<=(top+h-1u)/16u;y++)d->tiles[y][first/32u]|=bits;
  }else{
   for(unsigned y=top/16u;y<=(top+h-1u)/16u;y++){d->tiles[y][0]|=lo;d->tiles[y][1]|=hi;}
  }
}
static int tile_set(const DamageFrame *d,unsigned x,unsigned y)
{return !!(d->tiles[y][x/32]&(UINT32_C(1)<<(x%32)));}
static uint16_t tile_background(unsigned x,unsigned y)
{return x>=8&&x<32&&y>=1&&y<29?0x0841:0;}
static blt_result_t restore_damage(DamageFrame *d,blt_pixel_t *pixels,const blt_demo_backend_t *queued)
{
 for(unsigned y=0;y<30;y++)for(unsigned x=0;x<40;){
  if(!tile_set(d,x,y)){++x;continue;}
  unsigned first=x;uint16_t color=tile_background(x,y);
  do{++x;}while(x<40&&tile_set(d,x,y)&&tile_background(x,y)==color);
   if(queued)TRY(queued->fill(queued->ctx,d->frame+2u*(y*16u*640u+first*16u),640,(x-first)*16u,16,color,1));
   else TRY(blt_cpu_fill(pixels,640,first*16,y*16,(x-first)*16,16,color));
  target_restored_tiles+=x-first;
 }return BLT_OK;
}
static blt_result_t rect(Paint *p,int x,int y,int w,int h,uint16_t color)
{
    int right=x+w,bottom=y+h;
    if(x<0)x=0;
    if(y<0)y=0;
    if(right>640)right=640;
    if(bottom>480)bottom=480;
    if(x>=right||y>=bottom)return BLT_OK;
    return p->cpu->fill(p->cpu->ctx,p->frame+2u*((uint32_t)y*640u+(uint32_t)x),
                       640,(uint16_t)(right-x),(uint16_t)(bottom-y),color,1);
}
/* Fallback markers truncate finite local coordinates toward zero.
 * Clip to the 384x448 viewport at display offset (128,16). */
static blt_result_t marker(Paint *p,float x,float y,int radius,uint16_t color)
{
    int left,top,right,bottom;
    if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return BLT_OK;
    left=(int)x-radius;top=(int)y-radius;
    right=left+2*radius+1;bottom=top+2*radius+1;
    target_game_bullet_size_rect(left,top,2u*(unsigned)radius+1u,2u*(unsigned)radius+1u);
    if(left<0)left=0;
    if(top<0)top=0;
    if(right>384)right=384;
    if(bottom>448)bottom=448;
    if(left>=right||top>=bottom)return BLT_OK;
    return rect(p,left+128,top+16,right-left,bottom-top,color);
}
static blt_result_t label(Paint *p,int x,int y,const char *s,uint16_t color)
{
    return blt_text_draw(p->cpu,p->frame,640,(uint16_t)x,(uint16_t)y,s,color,1,1);
}
/* Five-pixel glyphs advance by six. Every key ends at x119 in the left gutter. */
static blt_result_t control_hint(Paint *p,int y,const char *function,const char *key)
{
    TRY(label(p,8,y,function,0xffff));
    return label(p,121-(int)strlen(key)*6,y,key,0x07ff);
}
#include "../unit11/src/target_perf_panel.inc"
static const rb_pool *pool(const Game *g)
{
    if(g->lastword_stage)return campaign_lastword_pool(g);
    if(g->stage==8)return campaign_extra_pool(g);
    if(g->stage>=6)return campaign_final_pool(g);
    if(g->stage==5)return campaign_stage5_pool(g);
    if(g->stage==4)return campaign_stage4b_pool(g);
    if(g->stage==3)return campaign_stage3_pool(g);
    return &g->bullets.base; /* Stages 1 and 2 share the core pool. */
}
unsigned target_game_render_bullet_count(const Game *g)
{
 const rb_pool *b=g?pool(g):NULL;const UiGameAdapter *a=target_game_adapter();
 return (b?b->active_count_snapshot:0)+(a&&a->game==g&&a->stress?a->stress->active:0);
}
/* Same public visual defaults/route dispatch as campaign_visual_dump.c.
 * No animation clocks advanced here: current state is presentation-only. */
typedef struct {const target_game_sprite_t *art;bool visible;uint8_t alpha;} BulletArt;
static BulletArt bullet_art(const Game *g,const rb_bullet *b,unsigned slot)
{
    int alpha=255,additive=0,offset=0;
#define VISUAL(T,F) do { T v; if(F(g,slot,&v)){alpha=v.alpha;additive=v.additive;offset=v.sprite_offset;} } while(0)
    if(g&&g->stage==5){VISUAL(CampaignStage5BulletVisual,campaign_stage5_bullet_visual);}
    else if(g&&g->stage==9){VISUAL(CampaignLastwordBulletVisual,campaign_lastword_bullet_visual);}
    /* Final/Extra getters return these same opaque, zero-offset defaults. */
#undef VISUAL
    /* Host composite clamps alpha <=0 to invisible, >=255 to opaque. */
    return (BulletArt){alpha>0?target_game_bullet_art(b->type,alpha,additive,offset):NULL,alpha>0,(uint8_t)(alpha>255?255:alpha>0?alpha:0)};
}
static blt_result_t bullet_draw(Paint *p,const rb_bullet *b,const target_game_sprite_t *art,unsigned slot,uint8_t alpha)
{
    if(art&&alpha<255){
        blt_result_t rc=target_game_sprite_with_alpha(p->cpu,p->frame,art,b->position.x,b->position.y,
            b->angle,slot,alpha,b->type==1||b->type==2);
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
        target_alpha_unsupported();
    }else if(art){
        if(b->type==1||b->type==2){
            blt_result_t rc=target_game_sprite_rotated_bullet(p->cpu,p->frame,art,
                b->position.x,b->position.y,b->angle,slot);
            if(rc!=BLT_ERR_UNSUPPORTED)return rc;
        }else if(p->queue_open){
            /* target_game_bullet_art returns immutable ROM descriptors. */
            return target_game_sprite_owned(p->cpu,p->frame,art,b->position.x,b->position.y,NULL);
        }else return target_game_sprite(p->cpu,p->frame,art,b->position.x,b->position.y);
    }
    if(!art&&alpha<255)target_alpha_unsupported();
    if(alpha<255){
        TargetAlphaSolid context;blt_demo_backend_t blended;
        target_alpha_solid_backend(p->cpu,alpha,&context,&blended);
        Paint fallback=*p;fallback.cpu=&blended;
        return marker(&fallback,b->position.x,b->position.y,2,0xffe0);
    }
    return marker(p,b->position.x,b->position.y,2,0xffe0);
}
static blt_result_t bullet(Paint *p,const Game *g,const rb_bullet *b,unsigned slot)
{
    BulletArt image=bullet_art(g,b,slot);
    return image.visible?bullet_draw(p,b,image.art,slot,image.alpha):BLT_OK;
}
static blt_result_t rotated_models(Paint *p,const target_game_rotated_model_t *items,unsigned count)
{
    unsigned first=0;
    while(first<count){
        unsigned consumed=0;
        blt_result_t rc=target_game_rotated_models(p->cpu,p->frame,items+first,count-first,&consumed);
        first+=consumed;if(rc==BLT_OK)return BLT_OK;
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
        const target_game_rotated_model_t *r=&items[first++];
        rb_bullet b={0};b.type=1;b.position=(rb_vec){r->x,r->y};b.angle=r->angle;
        TRY(bullet_draw(p,&b,target_game_rotated_art(r->art),r->slot,255));
    }
    return BLT_OK;
}
static blt_result_t model_items(Paint *p,const RiState *items)
{
    target_game_item_batch_t batch;bool batching=false;
    for(unsigned word=0;word<(RI_CAPACITY+31)/32;word++){
      uint32_t bits=ri_index_word(items,word);
      for(unsigned k=word*32;bits&&k<RI_CAPACITY;k++,bits>>=1){
        if(!(bits&1u)||!items->item[k].active)continue;
        const RiItem *item=&items->item[k];
        if(batching&&target_game_item_batch_add(&batch,item->type,item->x,item->y))continue;
        if(batching){TRY(target_game_item_batch_finish(p->cpu,&batch));batching=false;}
        blt_result_t rc=target_game_item_batch_begin(p->cpu,p->frame,item->type,item->x,item->y,&batch);
        if(rc==BLT_OK){batching=true;continue;}
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
        rc=target_game_item(p->cpu,p->frame,item->type,item->x,item->y);
        if(rc==BLT_ERR_UNSUPPORTED)TRY(marker(p,item->x,item->y,2,0x07e0));
        else TRY(rc);
      }
    }
    return batching?target_game_item_batch_finish(p->cpu,&batch):BLT_OK;
}
__attribute__((section(".data"))) volatile uint32_t target_rotated_capture_fused=1;
static __attribute__((noinline,optimize("O3"))) blt_result_t model_bullets(Paint *p,const Game *g,const rb_pool *pool)
{
    target_game_sprite_batch_t batch;
    target_game_rotated_model_t rotated[32];unsigned rotation_count=0;
    bool mixed=target_affine_mixed_enabled&&p->queue_open;
    bool fused=target_rotated_capture_fused&&mixed&&(!g||(g->stage!=5&&g->stage!=9&&!g->lastword_stage));
    const target_game_sprite_t *current=NULL;
    const rwbt_pool *native=g&&g->stage==9?campaign_lastword_bullet_pool(g):NULL;
    int seen=0,valid=0,type=0,color=0,offset=0;
    for(unsigned k=campaign_bullet_index_next(pool,0);k<RB_CAPACITY;k=campaign_bullet_index_next(pool,k+1)){
        const rb_bullet *b=&pool->bullets[k];BulletArt image;
        if(native){
            /* No simulation runs while this frame is captured. Metric validity
               depends only on this tuple; alpha/additive stay per-slot reads. */
            const rwbt_extra *x=&native->extra[k];
            if(!seen||type!=b->type||color!=b->color||offset!=x->sprite_offset){
                rwbt_metrics metrics;valid=rwbt_slot_metrics(native,k,&metrics);
                seen=1;type=b->type;color=b->color;offset=x->sprite_offset;
            }
            int alpha=valid?x->alpha:255;
            image=(BulletArt){alpha>0?target_game_bullet_art(b->type,alpha,
                valid?x->additive:0,valid?x->sprite_offset:0):NULL,alpha>0,(uint8_t)(alpha>255?255:alpha>0?alpha:0)};
        }else image=bullet_art(g,b,k);
        if(!image.visible)continue;
        if(image.alpha<255){
            if(current){TRY(blt_demo_queue_model_commit(&batch.span,batch.count));current=NULL;}
            if(rotation_count){TRY(rotated_models(p,rotated,rotation_count));rotation_count=0;}
            TRY(bullet_draw(p,b,image.art,k,image.alpha));continue;
        }
        if(fused&&(b->type==1||b->type==2)&&k<TARGET_BULLET_GEOMETRY_SLOTS&&isfinite(b->angle)){
            if(current){TRY(blt_demo_queue_model_commit(&batch.span,batch.count));current=NULL;}
            if(rotation_count){TRY(rotated_models(p,rotated,rotation_count));rotation_count=0;}
            unsigned next=k;
            blt_result_t rc=target_game_rotated_pool_models(p->cpu,p->frame,pool,k,&next);
            if(rc==BLT_OK&&next>k){
                /* The for-step resumes at this inclusive unconsumed slot. */
                k=next-1;continue;
            }
            if(rc!=BLT_OK){
                if(rc!=BLT_ERR_UNSUPPORTED)return rc;
                k=campaign_bullet_index_next(pool,next);if(k>=RB_CAPACITY)return rc;
                b=&pool->bullets[k];
                TRY(bullet_draw(p,b,target_game_bullet_art(b->type,255,0,0),k,255));
                continue;
            }
        }
        unsigned art=target_game_rotated_art_index(image.art);
        if(mixed&&(b->type==1||b->type==2)&&art<3&&k<TARGET_BULLET_GEOMETRY_SLOTS&&isfinite(b->angle)){
            if(current){TRY(blt_demo_queue_model_commit(&batch.span,batch.count));current=NULL;}
            rotated[rotation_count++]=(target_game_rotated_model_t){b->position.x,b->position.y,b->angle,k,art};
            if(rotation_count==32){TRY(rotated_models(p,rotated,rotation_count));rotation_count=0;}
            continue;
        }
        if(rotation_count){TRY(rotated_models(p,rotated,rotation_count));rotation_count=0;}
        if(image.art&&b->type!=1&&b->type!=2){
            if(current&&(current!=image.art||batch.count==batch.span.capacity)){
                TRY(blt_demo_queue_model_commit(&batch.span,batch.count));current=NULL;
            }
            if(!current){
                blt_result_t rc=target_game_sprite_batch_begin(p->cpu,p->frame,image.art,&batch);
                if(rc==BLT_OK)current=image.art;
                else if(rc!=BLT_ERR_UNSUPPORTED)return rc;
            }
            if(current){target_game_sprite_batch_add(&batch,b->position.x,b->position.y);continue;}
        }
        if(current){TRY(blt_demo_queue_model_commit(&batch.span,batch.count));current=NULL;}
        TRY(bullet_draw(p,b,image.art,k,image.alpha));
    }
    if(rotation_count)TRY(rotated_models(p,rotated,rotation_count));
    return current?blt_demo_queue_model_commit(&batch.span,batch.count):BLT_OK;
}
/* Always revoke the stack sink before an error or a serviced final wait. */
static blt_result_t frame_lasers(Paint *p,const Game *g,TargetBulletSizes *sizes,TargetEnemySizes *enemies)
{
    TargetBulletSizes *prior=target_game_bullet_size_sink;target_game_bullet_size_sink=sizes;
    TargetEnemySizes *previous=target_enemy_size_sink;target_enemy_size_sink=enemies;
    blt_result_t rc=target_game_lasers(p->cpu,p->frame,g);
    target_game_bullet_size_sink=prior;target_enemy_size_sink=previous;return rc;
}
static blt_result_t frame_bullets(Paint *p,const Game *g,const rb_pool *b,TargetBulletSizes *sizes,TargetEnemySizes *enemies)
{
    TargetBulletSizes *prior=target_game_bullet_size_sink;target_game_bullet_size_sink=sizes;
    TargetEnemySizes *previous=target_enemy_size_sink;target_enemy_size_sink=enemies;
    blt_result_t rc=BLT_OK;
    if(p->model_batch)rc=model_bullets(p,g,b);
    else for(unsigned k=campaign_bullet_index_next(b,0);k<RB_CAPACITY;k=campaign_bullet_index_next(b,k+1)){
        rc=bullet(p,g,&b->bullets[k],k);if(rc!=BLT_OK)break;
    }
    target_game_bullet_size_sink=prior;target_enemy_size_sink=previous;return rc;
}
/* Item/shot passes use only the combined extrema sink, never enemy counts. */
static blt_result_t item_pass(Paint *p,const Game *g)
{
    if(p->model_batch)TRY(model_items(p,&g->items));
    else for(unsigned k=ri_index_next(&g->items,0);k<RI_CAPACITY;k=ri_index_next(&g->items,k+1)){
        const RiItem *item=&g->items.item[k];
        blt_result_t rc=target_game_item(p->cpu,p->frame,item->type,item->x,item->y);
        if(rc==BLT_ERR_UNSUPPORTED)TRY(marker(p,item->x,item->y,2,0x07e0));
        else TRY(rc);
    }
    return BLT_OK;
}
static blt_result_t frame_items(Paint *p,const Game *g,TargetBulletSizes *sizes)
{
    TargetBulletSizes *prior=target_game_bullet_size_sink;target_game_bullet_size_sink=sizes;
    blt_result_t rc=item_pass(p,g);target_game_bullet_size_sink=prior;return rc;
}
static blt_result_t shot_pass(Paint *p,const Game *g,unsigned *count)
{
    for(unsigned k=0;k<BD_POOL_CAPACITY;k++)if(g->shots[k].state){
        if(count)++*count;
        if(g->shots[k].state==1){
            double vx=g->shot_vx[k],vy=g->shot_vy[k];
            double angle=(vx!=0||vy!=0)?atan2(-vx,-vy)*ART_DEGREES:0;
            blt_result_t rc=target_game_sprite_rotated(p->cpu,p->frame,
                &target_shot_chevron_art,g->shot_x[k],g->shot_y[k],angle);
            if(rc!=BLT_ERR_UNSUPPORTED){TRY(rc);continue;}
        }
        /* HIT-state shots are drawn as cyan markers. */
        TRY(marker(p,g->shot_x[k],g->shot_y[k],1,0x07ff));
    }
    return BLT_OK;
}
static blt_result_t frame_shots(Paint *p,const Game *g,TargetBulletSizes *sizes,unsigned *count)
{
    TargetBulletSizes *prior=target_game_bullet_size_sink;target_game_bullet_size_sink=sizes;
    blt_result_t rc=shot_pass(p,g,count);target_game_bullet_size_sink=prior;return rc;
}
static TargetBulletSizes displayed_bullet_sizes[2],bullet_size_snapshot;
static unsigned displayed_player_shots[2],displayed_items[2],scene_player_snapshot,scene_items_snapshot;
static unsigned displayed_total[2],scene_enemies_snapshot,scene_total_snapshot;
volatile uint32_t target_player_shot_count,target_item_count;
volatile uint32_t target_enemy_actor_count,target_total_object_count;
static const Game *bullet_size_owner;
static uint32_t bullet_size_serial,bullet_size_session,bullet_size_tick;
static int bullet_size_stage,bullet_size_valid;
volatile uint32_t target_bullet_size_min,target_bullet_size_max;
static void bullet_size_text(char *text,size_t cap,const char *prefix,unsigned w,unsigned h)
{
    if(!w){size_t n=strlen(prefix);memcpy(text,prefix,n);memcpy(text+n,"--",3);return;}
    size_t used=target_hud_decimal(text,cap,prefix,w,0);
    (void)target_hud_decimal(text+used,cap-used," X ",h,0);
}
static blt_result_t bullet_size_panel(Paint *p,const TargetBulletSizes *sizes,unsigned player_shots,unsigned item_count,unsigned enemy_count,unsigned total_count)
{
    unsigned side=p->frame==DEMO9_FRAME_B;
    target_bullet_size_min=((uint32_t)sizes->min_width<<16)|sizes->min_height;
    target_bullet_size_max=((uint32_t)sizes->max_width<<16)|sizes->max_height;
    target_player_shot_count=player_shots;target_item_count=item_count;
    target_enemy_actor_count=enemy_count;target_total_object_count=total_count;
    if(p->retained&&!memcmp(sizes,displayed_bullet_sizes+side,sizeof *sizes)&&
       displayed_player_shots[side]==player_shots&&displayed_items[side]==item_count&&
       displayed_total[side]==total_count)return BLT_OK;
    char text[24];TRY(rect(p,520,204,112,86,0));
    TRY(label(p,520,206,"OBJECT SIZE PX",0x07ff));
    bullet_size_text(text,sizeof text,"MAX ",sizes->max_width,sizes->max_height);
    TRY(label(p,520,220,text,0xffff));
    bullet_size_text(text,sizeof text,"MIN ",sizes->min_width,sizes->min_height);
    TRY(label(p,520,234,text,0xffff));
    (void)target_hud_decimal(text,sizeof text,"MY.SHOTS ",player_shots,0);
    TRY(label(p,520,248,text,0xffff));
    (void)target_hud_decimal(text,sizeof text,"PICKUPS ",item_count,0);
    TRY(label(p,520,262,text,0xffff));
    displayed_bullet_sizes[side]=*sizes;displayed_player_shots[side]=player_shots;
    (void)target_hud_decimal(text,sizeof text,"TOTAL ",total_count,0);
    TRY(label(p,520,276,text,0xffff));
    displayed_items[side]=item_count;displayed_total[side]=total_count;return BLT_OK;
}
#include "target_enemy_panel.inc"
/* Existing host enemy/enemy_heavy binding. No new animation clock.
 * Hidden actors never produce even a diagnostic marker. */
static blt_result_t enemy(Paint *p,const Game *g,unsigned slot,float x,float y,
                          int boss,int hidden)
{
    float width=0,height=0;
    /* Count the authoritative active actor traversal, including hidden actors.
       Clipping and no_sprite affect drawing, not this activity count. */
    ++p->enemy_count;
    if(hidden)return BLT_OK;
    if(g->stage==8){CampaignExtraGeometry v;
        if(campaign_extra_geometry(g,slot,&v)){width=v.width;height=v.height;}}
    else if(g->stage==9){CampaignLastwordGeometry v;
        if(campaign_lastword_geometry(g,slot,&v)){width=v.width;height=v.height;}}
    /* Last Word boss canvases have immutable build-time derivatives of
       the existing heavy art. Preserve script coordinates, hidden flags and
       all collision/ANM state; no per-frame resizing or geometry mutation. */
    if(g->stage==9&&boss&&width>0&&height>0){
        blt_result_t rc=target_game_lastword_boss(p->cpu,p->frame,width,height,x,y);
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
    }
    /* Other unsupported scaled actors keep their existing diagnostic path. */
    if(width>0&&height>0&&(width!=32.0f||height!=32.0f))
        return marker(p,x,y,6,0xf800);
    return target_game_sprite(p->cpu,p->frame,
                              boss?&target_enemy_heavy_art:&target_enemy_art,x,y);
}
/* Public program getters preserve actual actor coordinates across routes. */
#define ACTORS_RANGE(type,getter,limit,first,next) do { const type *v=(getter)(g); \
    if(v) for(unsigned k=(first);k<(limit);k=(next)) if(v->actors[k].active) \
        TRY(enemy(p,g,k,v->actors[k].motion.world.x,v->actors[k].motion.world.y, \
                  v->actors[k].boss_slot>=0,v->actors[k].no_sprite)); \
} while(0)
#define ACTORS(type,getter,limit) ACTORS_RANGE(type,getter,limit,0,k+1)
/* Numeric HUD lies wholly outside the playfield. Native queued rendering may
 * capture it before the serviced wait; its colors/pixels and final order agree. */
static blt_result_t hud_numeric(Paint *p,const DamageKey *tail)
{
    char text[64];
#define HUD(field,formatter,y) do { \
    if(!p->prior||p->prior->field!=tail->field){ \
        if(p->retained)TRY(rect(p,8,y,115,7,0)); \
        (void)formatter(text,sizeof text,tail->field);TRY(label(p,8,y,text,0xffff)); \
    } \
} while(0)
    HUD(stage,target_hud_stage,38);
    HUD(lives,target_hud_lives,52);
    HUD(power,target_hud_power,66);
    HUD(tick,target_hud_tick,80);
    HUD(status,target_hud_status,94);
    HUD(bombs,target_hud_bombs,108);
#undef HUD
    return BLT_OK;
}
static blt_result_t alpha_counts(Paint *p,int y)
{
 char text[32];TRY(rect(p,8,y,116,36,0));
 snprintf(text,sizeof text,"A HW %lu/%lu",(unsigned long)target_alpha_last_hw_jobs,(unsigned long)target_alpha_last_hw_done);
 TRY(label(p,8,y,text,0x07ff));
 target_hud_decimal(text,sizeof text,"A CPU PX ",target_alpha_last_cpu_pixels,0);TRY(label(p,8,y+12,text,0xffff));
 target_hud_decimal(text,sizeof text,"ART FALL ",target_alpha_last_other,0);return label(p,8,y+24,text,0xffff);
}
#include "target_stress_render.inc"
static blt_result_t gameplay(Paint *p,const UiGameAdapter *a,bool enemy_details)
{
    const Game *g=a->game;const UiStress *stress=a->stress;
    bool pure=stress&&stress->pure;
    RP_BEGIN;
    const rb_pool *b=pool(g);
    int marker_supported=1;
    if(!b)return BLT_ERR_NULL;
    /* Four non-overlapping edges avoid painting the covered interior twice. */
    TRY(rect(p,127,15,386,1,0x7bef));
    TRY(rect(p,127,464,386,1,0x7bef));
    TRY(rect(p,127,16,1,448,0x7bef));
    TRY(rect(p,512,16,1,448,0x7bef));
    /* CFL2: one exact large playfield rectangle, same order after four CPU edges. */
    if(p->model_batch)TRY(rect(p,128,16,384,448,0x0841));
    else if(p->retained){}
    else if(p->background)TRY(p->background->fill(p->background->ctx,
        p->frame+2u*(16u*640u+128u),640,384,448,0x0841,1));
    else TRY(rect(p,128,16,384,448,0x0841));
    damage_recording=!p->model_batch;
    RP_TICK(1);
    if(g->lastword_stage){ACTORS(rwp_state,campaign_lastword_program,RWP_ACTORS);}
    else if(g->extra_stage){ACTORS(rxp_state,campaign_extra_program,RXP_ACTORS);}
    else if(g->final_stage){ACTORS(r6p_state,campaign_final_program,R6P_ACTORS);}
    else if(g->stage5){ACTORS(r5p_state,campaign_stage5_program,R5P_ACTORS);}
    else if(g->stage4b){ACTORS(r4b_state,campaign_stage4b_program,R4B_ACTORS);}
    else if(g->stage3){ACTORS_RANGE(r3p_state,campaign_stage3_program,R3P_ACTORS,campaign_stage3_actor_next(g,0),campaign_stage3_actor_next(g,k+1));}
    else if(g->stage2){ACTORS(rsp_state,campaign_stage2_program,RSP_ACTORS);}
    else {
        /* Stage1 exporter has one authoritative road actor list. Do not
         * render boss/familiar diagnostic arrays again as duplicate sprites. */
        const rbc_state *control=g->boss_kind==2?&g->endboss.boss:&g->midboss.boss;
        for(unsigned k=rr_index_next(&g->road,0);k<RR_CAPACITY;k=rr_index_next(&g->road,k+1)){
            const rr_actor *a=&g->road.actors[k];
            TRY(enemy(p,g,k,a->motion.world.x,a->motion.world.y,
                      a->id==g->boss_id&&control->active,0));
        }
    }
    if(stress)TRY(stress_actors(p,stress));
    /* Sample existing passes at the HUD cadence; the laser pass uses its
       already transformed body vertices and runs before any player/item pass. */
    const TargetPerfHudSnapshot *size_hud=target_live_perf_snapshot();
    bool sample_sizes=!target_live_perf_enabled()||!p->retained||!bullet_size_valid||
        bullet_size_owner!=g||bullet_size_stage!=g->stage||bullet_size_tick>g->tick||
        bullet_size_serial!=size_hud->serial||bullet_size_session!=size_hud->session;
    TargetBulletSizes bullet_sizes=sample_sizes?(TargetBulletSizes){0}:bullet_size_snapshot;
    TargetEnemySizes *sample_enemies=sample_sizes?enemy_sizes_begin(enemy_details):NULL;
    p->enemy_sampling=sample_enemies!=NULL;
    TRY(frame_lasers(p,g,sample_sizes?&bullet_sizes:NULL,sample_enemies));
    const blt_demo_backend_t *original=p->native_cpu?p->native_cpu:p->cpu;
    bool queued=p->queue_open;
    if(p->queued&&!queued){
        blt_result_t rc=blt_demo_queue_begin(original,p->frame,&p->cpu);
        if(rc==BLT_OK)queued=true;
        else if(rc!=BLT_ERR_UNSUPPORTED)return rc;
    }
    RP_TICK(2);
    unsigned player_shots=sample_sizes?0:scene_player_snapshot;
    /* RiState.count covers every active pickup type, not only P/power items. */
    unsigned item_count=sample_sizes?g->items.count:scene_items_snapshot;
    unsigned enemy_count=sample_sizes?p->enemy_count:scene_enemies_snapshot;
    unsigned total_count=scene_total_snapshot;
    TRY(frame_items(p,g,sample_sizes?&bullet_sizes:NULL));
    RP_TICK(3);
    TRY(frame_shots(p,g,sample_sizes?&bullet_sizes:NULL,sample_sizes?&player_shots:NULL));
    RP_TICK(4);
    /* Everything consulted after a serviced GPU wait belongs to this captured
       model. Native logic may finish a stage and release g during that wait. */
    float player_x=g->x,player_y=g->y;
    bool player_dead=!pure&&g->death_timer!=0;
    bool player_shield=!pure&&g->stress_immunity&&!player_dead;
    bool player_visible=!pure&&(!g->invuln||(g->tick/4u)%2u==0u);
    DamageKey tail={0};tail.stage=g->stage;tail.lives=g->lives;
    tail.power=g->power;tail.tick=g->tick;tail.status=g->status;tail.bombs=g->items.bombs;
    RcaPlayer shape;
    if(!game_player_collision_shape(g,&shape))return BLT_ERR_NULL;
    TargetMarkerView view={shape.position.x,shape.position.y,shape.hurt_half,
        rca_player_valid(&shape),rca_player_contact_can_kill(&shape),
        target_game_marker_alpha8(g)};
    TRY(frame_bullets(p,g,b,sample_sizes?&bullet_sizes:NULL,sample_enemies));
    if(stress)TRY(stress_bullets(p,stress,sample_sizes?&bullet_sizes:NULL,sample_enemies));
    if(sample_sizes){
        /* Match the existing BULLETS publication rather than adding a newer
           pool count to older displayed components. Capture before service. */
        unsigned enemy_bullets=target_live_perf_enabled()?size_hud->bullets:b->active_count_snapshot;
        total_count=enemy_bullets+player_shots+item_count+enemy_count+target_laser_active_count;
        scene_enemies_snapshot=enemy_count;scene_total_snapshot=total_count;
        bullet_size_snapshot=bullet_sizes;scene_player_snapshot=player_shots;scene_items_snapshot=item_count;
        bullet_size_owner=g;bullet_size_stage=g->stage;
        bullet_size_tick=tail.tick;bullet_size_serial=size_hud->serial;
        bullet_size_session=size_hud->session;bullet_size_valid=1;
    }
    /* ROM player art can retire in painter order with the captured world.
       Its position/visibility no longer needs CPU work after a serviced wait. */
    bool queued_player=queued&&p->model_batch&&(!p->advanced||!p->advanced->enabled);
    if(queued_player){
        if(player_dead)TRY(target_game_sprite(p->cpu,p->frame,&target_death_art,player_x,player_y));
        else if(player_visible)
            TRY(target_game_adv_sprite(p->advanced,p->cpu,p->frame,&target_player_art,player_x,player_y));
        if(player_shield)TRY(target_game_sprite_owned(p->cpu,p->frame,&invincible_shield_art,player_x,player_y,NULL));
    }
    if(queued&&!stress){damage_recording=0;TRY(hud_numeric(p,&tail));damage_recording=!p->model_batch;}
    RP_TICK(5);
    if(queued){
        blt_result_t rc=blt_demo_queue_finish(true);p->cpu=original;
        if(rc!=BLT_OK)return rc;
    }
    RP_TICK(6);
    if(!queued_player){
    if(player_dead)TRY(target_game_sprite(p->cpu,p->frame,&target_death_art,player_x,player_y));
    else if(player_visible)
        TRY(target_game_adv_sprite(p->advanced,p->cpu,p->frame,&target_player_art,player_x,player_y));
    if(player_shield)TRY(target_game_sprite_owned(p->cpu,p->frame,&invincible_shield_art,player_x,player_y,NULL));
    }
    if(!pure){
        blt_result_t rc=target_marker_draw_focus_selected(p->cpu,p->frame,&target_marker_tables,&view);
        if(rc==BLT_ERR_UNSUPPORTED)marker_supported=0;
        else TRY(rc);
        /* Unsupported descriptor/backend is labelled, never an approximate circle. */
    }
    /* Retain side-panel pixels outside the moving playfield. Each numeric
       format is <=17 glyphs (101px), within this 115px black span. */
    damage_recording=0;
    if(!queued&&!stress)TRY(hud_numeric(p,&tail));
    TRY(bullet_size_panel(p,&bullet_sizes,player_shots,item_count,enemy_count,total_count));
    if(!p->retained){
    if(!target_live_perf_enabled()){
    TRY(label(p,520,40,"PLAYER ART",0xffff));
    TRY(label(p,520,54,"RED FALLBACK",0xf800));
    TRY(label(p,520,68,"YELLOW FALLBACK",0xffe0));
    TRY(label(p,520,82,"CYAN FALLBACK",0x07ff));
    TRY(label(p,520,96,"GREEN FALLBACK",0x07e0));
    TRY(label(p,520,124,"LASER GEOMETRY",0xfd20));
    TRY(label(p,520,138,"PARTIAL EFFECTS",0xfd20));
    TRY(label(p,520,152,marker_supported?"PLAYER AABB":"AABB UNAVAILABLE",0xfd20));
    }
    if(!stress)TRY(control_hint(p,450,"ADVANCE","X"));
    }
    RP_TICK(7);++target_render_profile_calls;
    return BLT_OK;
}
static const char *title(UiState s)
{
    static const char *names[UI_STATE_COUNT]={"TITLE","MODE","EXTRA","LASTWORD","HELP","PLAYING","PAUSED","QUIT CONFIRM","RESULTS","GAME OVER","ERROR","PRACTICE S1 N SHOT0","MAIN SELECT","DEMO CENTER","BASIC DEMO","BOSS STRESS","ALPHA COLORPLAY","ALPHA SHOWCASE","PAUSED"};
    return (unsigned)s<UI_STATE_COUNT&&names[s]?names[s]:"UNKNOWN";
}
static const char *item(const UiShell *u,int i)
{
    UiState s=u->state;
    static const char *mode[]={"MAIN","EXTRA","LASTWORD","PRACTICE S1","HELP"};
    static const char *lastword[]={"205","207","217"};
    static const char *demo[UI_DEMO_COUNT]={"BASIC DEMO","BITBLT TEST","ALPHA COLORPLAY","ALPHA SHOWCASE","MAIN 1 STRESS","BOSS STRESS","PURE STRESS"};
    switch(s){
    case UI_DEMO_CENTER:return demo[i];
    case UI_TITLE:return i==0?"START":i==1?"HELP":"DEMO CENTER";
    case UI_MODE:return mode[i];
    case UI_MAIN_SELECT:return ui_main_stage_name(i);
    case UI_EXTRA:return i?"SHOWCASE":"EARNED";
    case UI_LASTWORD:return lastword[i];
    case UI_SPELL_PRACTICE:return i==0?"CARD 004":i==1?"CARD 008":"CARD 011";
    case UI_PAUSED:return i==0?"RESUME":i==1?(u->invincible?"INVINCIBLE: ON":"INVINCIBLE: OFF"):i==2?(u->enemy_details?"ENEMY SIZES: ON":"ENEMY SIZES: OFF"):i==3?"HELP":"QUIT";
    case UI_STRESS_PAUSED:return i==0?"RESUME":i==1?(u->enemy_details?"BULLET STATS: ON":"BULLET STATS: OFF"):"QUIT";
    case UI_QUIT_CONFIRM:return i?"QUIT":"BACK";
    case UI_RESULTS:case UI_GAMEOVER:return i?"TITLE":"RETRY";
    case UI_ERROR:return "TITLE";
    default:return "BACK";
    }
}
static blt_result_t paint_scene(const blt_demo_backend_t *cpu,uint32_t frame,
                              const UiShell *u,const UiGameAdapter *a,TargetGameAdv *advanced,const blt_demo_backend_t *clear,bool retained,const DamageKey *prior,const blt_demo_backend_t *native_cpu,bool queue_open,bool attract_prompt_on)
{
    Paint p={cpu,frame,advanced,clear,retained,prior,false,queue_open,native_cpu,queue_open&&blt_demo_queue_model_backend(cpu),0,false};
    int n;
    if(!cpu||!cpu->fill||!u||!a)return BLT_ERR_NULL;
    UiShell captured_ui=*u;u=&captured_ui;
    p.queued=a->game&&!clear&&(!advanced||!advanced->enabled);
    if((unsigned)u->state>=UI_STATE_COUNT)return BLT_ERR_GEOMETRY;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(u->state==UI_PLAYING&&!a->game)return BLT_ERR_NULL;
    /* CFL2: select only this full-screen clear. Never replace p.cpu. */
    if(retained){}
    else if(clear)TRY(clear->fill(clear->ctx,frame,640,640,480,0,1));
    else {
        blt_pixel_t *pixels;
        if(a->game&&blt_demo_cpu_map_rect(cpu,frame,640,640,480,&pixels)==BLT_OK){
            /* Gameplay immediately covers the complete bordered playfield.
               Clear its exterior once instead of writing that interior twice.
               Wrapped backends retain the original command/error sequence. */
            TRY(blt_cpu_fill(pixels,640,0,0,640,15,0));
            TRY(blt_cpu_fill(pixels,640,0,465,640,15,0));
            TRY(blt_cpu_fill(pixels,640,0,15,127,450,0));
            TRY(blt_cpu_fill(pixels,640,513,15,127,450,0));
        }else TRY(rect(&p,0,0,640,480,0));
    }
    if(a->game)TRY(gameplay(&p,a,u->enemy_details!=0));
    damage_recording=0;
    TRY(perf_panel(&p));
    if(a->game||a->stress)TRY(enemy_size_panel(&p,u->enemy_details!=0));
    bool show_invincible=u->invincible||u->attract||(a->stress&&!a->stress->pure);
    if(a->game&&!a->game->stress_no_player&&(!p.retained||!p.prior||
       p.prior->invincible!=show_invincible)){
      /* This label is outside every moving playfield and timer rectangle.
         Each framebuffer retains its own state; redraw only on a change. */
      TRY(rect(&p,520,398,112,12,0));
      if(show_invincible)TRY(label(&p,520,398,"INVINCIBLE",0x07ff));
    }
    if(!retained){
    TRY(label(&p,8,176,"CONTROLS",0x07ff));
    if(a->stress){
      if(u->state==UI_STRESS_PAUSED){
        TRY(control_hint(&p,194,"MENU","UP/DOWN"));
        TRY(control_hint(&p,208,"CONFIRM","X"));
        TRY(control_hint(&p,222,"RESUME","START"));
      }else{
        TRY(control_hint(&p,194,"REMOVE 8","LEFT"));
        TRY(control_hint(&p,208,"ADD 8","RIGHT"));
        TRY(control_hint(&p,222,"BULLET","UP/DOWN"));
        TRY(control_hint(&p,236,"RESET","X"));
        TRY(control_hint(&p,250,"PAUSE","START"));
      }
      TRY(control_hint(&p,264,"ALPHA ALL","KEY0"));
    }else{
      TRY(control_hint(&p,194,"FIRE / OK","X"));
      TRY(control_hint(&p,208,"BOMB","O / R2"));
      TRY(control_hint(&p,222,"SLOW","L2"));
      TRY(control_hint(&p,236,"PAUSE","START"));
      TRY(control_hint(&p,250,"MENU/MOVE","DPAD"));
      TRY(control_hint(&p,264,"MOVE","STICK"));
      TRY(control_hint(&p,278,"GLOBAL ALPHA","KEY0"));
      TRY(label(&p,8,288,"BASIC DEMO",0x07ff));
      TRY(control_hint(&p,304,"CPU/HW","KEY0"));
      TRY(control_hint(&p,318,"32..256","KEY1"));
    }
    if(!a->stress){
    TRY(label(&p,8,4,"FPGA GRAPHICS SYSTEM",0xfd20));
    TRY(label(&p,8,24,target_focus_enabled()?"ALPHA ALL HW":
        target_focus_trial_state==TARGET_FOCUS_REFUSED?"ALPHA REFUSED":"ALPHA ALL CPU",0x07ff));

    }
    }
    if(a->game&&!a->stress&&(!p.retained||!p.prior||p.prior->perf_serial!=target_live_perf_snapshot()->serial))
      TRY(alpha_counts(&p,128));
    if(a->stress){
      TRY(stress_panel(&p,a));
      if(u->state==UI_BOSS_STRESS)return BLT_OK;
    }
    if(u->state==UI_PLAYING){
      if(attract_prompt_on){
        /* Moving-field damage must include the prompt on both framebuffers. */
        damage_recording=1;
        TRY(blt_text_draw(p.cpu,p.frame,640,239,354,"PRESS TO START",0,2,1));
        TRY(blt_text_draw(p.cpu,p.frame,640,237,352,"PRESS TO START",0xffff,2,1));
        damage_recording=0;
      }
      bool timer_changed=!p.retained||!p.prior||p.prior->attract!=u->attract||
        p.prior->stage_wait!=(int)target_stage_wait_active||
        p.prior->attract_remaining!=target_attract_remaining||
        p.prior->stage_wait_remaining!=target_stage_wait_remaining||
        p.prior->boss_wait!=(int)target_boss_wait_active||
        p.prior->boss_wait_remaining!=target_boss_wait_remaining;
      if(!timer_changed)return BLT_OK;
      TRY(rect(&p,520,412,112,48,0));
      if(u->attract){char text[40];
        TRY(label(&p,520,414,"DEMO INVINCIBLE",0x07ff));
        target_hud_decimal(text,sizeof text,"RESET IN ",target_attract_remaining,0);
        TRY(label(&p,520,430,text,0xffff));
        TRY(label(&p,520,446,"INPUT TO MENU",0xffff));
      }else if(target_stage_wait_active){char text[40];
        TRY(label(&p,520,414,"NEXT STAGE",0x07ff));
        target_hud_decimal(text,sizeof text,"IN ",target_stage_wait_remaining,0);
        TRY(label(&p,520,430,text,0xffff));
      }else if(target_boss_wait_active){char text[40];
        TRY(label(&p,520,414,"BOSS READY",0x07ff));
        target_hud_decimal(text,sizeof text,"IN ",target_boss_wait_remaining,0);
        TRY(label(&p,520,430,text,0xffff));
      }
      return BLT_OK;
    }
    damage_recording=1;
    TRY(rect(&p,160,80,320,300,0x1082));
    TRY(label(&p,178,96,title(u->state),0xffff));
    if(u->state==UI_HELP){
        TRY(label(&p,178,124,"DPAD MENU  LEFT STICK MOVE",0xffff));
        TRY(label(&p,178,144,"LEFT STICK IN PLAYING ONLY",0xffff));
        TRY(label(&p,178,164,"L2 SLOW  CROSS FIRE AND CONFIRM",0xffff));
        TRY(label(&p,178,184,"BOMB O / R2  O MENU BACK",0xffff));
        TRY(label(&p,178,204,"START PAUSE / INVINCIBLE OPTION",0xffff));
        TRY(label(&p,178,224,"AFTER RECONNECT OR MODE CHANGE",0x07ff));
        TRY(label(&p,178,244,"RELEASE BUTTONS AND CENTER STICK",0x07ff));
        TRY(label(&p,178,264,"KEY0 ALPHA CPU / HW TOGGLE",0x07ff));
        TRY(label(&p,178,284,"ORANGE LASER CENTER DANGER",0xfd20));
        TRY(label(&p,178,304,"NOT COMPLETE VISUAL GAMEPLAY",0xfd20));
        TRY(label(&p,178,340,"CONFIRM BACK",0xffff));
        return BLT_OK;
    }
    n=ui_item_count(u->state);
    if(u->selection<0||u->selection>=n)return BLT_ERR_GEOMETRY;
    for(int i=0;i<n;i++){
        if(i==u->selection)TRY(rect(&p,170,120+i*24,280,18,0x39e7));
        TRY(label(&p,180,125+i*24,item(u,i),0xffff));
    }
    if(u->state==UI_MAIN_STAGE){
        TRY(label(&p,178,280,"ALL SIX STAGES AVAILABLE",0x07ff));
        if(u->selection>=5)TRY(label(&p,178,296,u->selection==5?"CONFIRM START 6A":"CONFIRM START 6B",0x07ff));
    }
    if(u->state==UI_LASTWORD)TRY(label(&p,178,280,u->showcase?"SHOWCASE":"FREE ENTRY",0x07ff));
    if(u->state==UI_SPELL_PRACTICE)TRY(label(&p,178,280,"NORMAL SHOT0 FREE ENTRY",0x07ff));
    if(u->state==UI_ERROR&&u->error_reason==UI_ERROR_CPU_DEBT)
        TRY(label(&p,178,288,"CPU OVERLOAD",0xfd20));
    if(u->blocked)TRY(label(&p,178,312,u->state==UI_DEMO_CENTER&&u->selection>=UI_DEMO_MAIN1_STRESS?"STRESS START FAILED":"LOCKED OR UNAVAILABLE",0xf800));
    if(u->event_neutral_required)TRY(label(&p,178,332,"RELEASE ALL CONTROLS",0xfd20));
    return BLT_OK;
}
/* Exclusive CPU-owned buffers retain a base canvas between visits. Every
 * content write is observed at the CPU resolver, including bulk text/sprites.
 * Hardware/advanced backends keep their original complete-paint path. */
static blt_result_t paint(const blt_demo_backend_t *cpu,uint32_t frame,
 const UiShell *u,const UiGameAdapter *a,TargetGameAdv *advanced,const blt_demo_backend_t *clear)
{
 blt_pixel_t *pixels;
 DamageFrame *d=&damage_frames[frame==DEMO9_FRAME_B];
 bool attract_prompt_on=u&&u->attract&&((demo9_ticks()/UINT64_C(50000000))&1u)==0;
 damage_recording=0;
  if((frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)||!u||!a||clear||(advanced&&advanced->enabled)||
    blt_demo_cpu_map_rect(cpu,frame,640,640,480,&pixels)!=BLT_OK){
  d->valid=0;return paint_scene(cpu,frame,u,a,advanced,clear,false,NULL,cpu,false,attract_prompt_on);
 }
 DamageKey key;memset(&key,0,sizeof key);key.game=a->game;
 key.tick=a->game?a->game->tick:a->stress?a->stress->tick:0;key.status=a->game?a->game->status:0;
 key.stress_serial=a->stress?a->stress->serial:0;
  key.lives=a->game?a->game->lives:0;key.power=a->game?a->game->power:0;
  key.bombs=a->game?a->game->items.bombs:0;
  key.perf_serial=target_live_perf_enabled()?target_live_perf_snapshot()->serial:0;
 key.stage=a->game?a->game->stage:0;key.state=u->state;key.selection=u->selection;
 key.showcase=u->showcase;key.lastword=u->lastword_id;key.blocked=u->blocked;
 key.neutral=u->event_neutral_required;
 key.error_reason=u->error_reason;key.focus_trial=target_focus_trial_state;
 key.invincible=u->invincible||u->attract||(a->stress&&!a->stress->pure);
 key.enemy_details=u->enemy_details;
 key.attract=u->attract;key.attract_prompt_on=attract_prompt_on;key.stage_wait=(int)target_stage_wait_active;
 key.attract_remaining=target_attract_remaining;key.stage_wait_remaining=target_stage_wait_remaining;
 key.boss_wait=(int)target_boss_wait_active;key.boss_wait_remaining=target_boss_wait_remaining;
 key.enemy_page=a->game&&u->enemy_details?(unsigned)(demo9_ticks()/ENEMY_PAGE_TICKS):0;
 if(d->valid&&d->owner==cpu->ctx&&!memcmp(&key,&d->key,sizeof key)){
  ++target_unchanged_frames;return BLT_OK;
 }
 bool retained=d->valid&&d->owner==cpu->ctx&&a->game&&(u->state==UI_PLAYING||u->state==UI_BOSS_STRESS)&&
     d->key.game==a->game&&d->key.stage==key.stage&&d->key.state==u->state&&
     d->key.stress_serial==key.stress_serial&&
     d->key.focus_trial==key.focus_trial&&d->key.enemy_details==key.enemy_details;
 if(a->game)TRY(target_alpha_frame_begin(frame));
 const blt_demo_backend_t *draw=cpu;bool queue_open=false;
 if(a->game&&blt_demo_queue_enabled()){
  blt_result_t rc=blt_demo_queue_begin(cpu,frame,&draw);
  if(rc==BLT_OK)queue_open=true;
  else if(rc!=BLT_ERR_UNSUPPORTED)return rc;
 }
 if(retained&&!blt_demo_queue_model_backend(draw)){uint64_t before=demo9_ticks();blt_result_t rc=restore_damage(d,pixels,queue_open?draw:NULL);target_render_profile_ticks[0]+=demo9_ticks()-before;if(rc!=BLT_OK){d->valid=0;return rc;}++target_retained_frames;}
 memset(d->tiles,0,sizeof d->tiles);d->frame=frame;d->owner=cpu->ctx;d->valid=0;
 blt_result_t rc=blt_demo_cpu_damage_sink(cpu,record_damage,d);
 if(rc!=BLT_OK)return rc;
 rc=paint_scene(draw,frame,u,a,advanced,clear,retained,retained?&d->key:NULL,cpu,queue_open,attract_prompt_on);
 blt_demo_cpu_damage_sink(NULL,NULL,NULL);damage_recording=0;
 target_alpha_frame_end(rc);
 if(rc==BLT_OK){d->key=key;d->valid=1;}
 return rc;
}
blt_result_t target_game_paint(const blt_demo_backend_t *cpu,uint32_t frame,
 const UiShell *u,const UiGameAdapter *a)
{return paint(cpu,frame,u,a,NULL,NULL);}
#include "basic_four_loads.inc"
static blt_result_t render(demo9_app_t *app,const UiShell *u,const UiGameAdapter *a,TargetGameAdv *advanced,const blt_demo_backend_t *clear)
{
    blt_result_t rc;
    if(!app||!app->display)return BLT_ERR_NULL;
    if(app->display->frozen||!app->display->buffers.initialized||app->display->buffers.flip_pending)return BLT_ERR_BUSY;
    app->frame=app->display->buffers.back_addr;
    rc=target_game_adv_frame(advanced,app,app->frame);
    if(rc!=BLT_OK){app->display->frozen=true;return rc;}
    rc=demo9_frame_begin(app->display,app->frame);
    if(rc!=BLT_OK){app->display->frozen=true;return rc;}
    /* Display scanout only reads DDR. In the exclusive CPU path no device
       writes these buffers between frames, so invalidating the whole data
       cache here discards valid game/art data for no coherence benefit.
       Keep the existing invalidate for selected hardware drawing paths. */
    if(clear||(advanced&&advanced->enabled))
        demo9_from_device();
    else demo9_to_device();
    target_basic_prepare(u);target_advanced_prepare(u&&u->state==UI_ADVANCED_DEMO,u?u->basic_serial:0);
    if(u&&(u->state==UI_BASIC_DEMO||u->state==UI_ADVANCED_DEMO||u->state==UI_ALPHA_SHOWCASE)){
        damage_frames[0].valid=damage_frames[1].valid=0;
    }
    rc=u&&u->state==UI_BASIC_DEMO?basic_render(app,u):u&&u->state==UI_ADVANCED_DEMO?target_advanced_render(app):u&&u->state==UI_ALPHA_SHOWCASE?target_alpha_showcase_render(app,u->alpha_show_key!=0,u->alpha_show_value,u->alpha_show_auto!=0):paint(&app->cpu,app->frame,u,a,advanced,clear);
    demo9_to_device();
    if(rc!=BLT_OK)app->display->frozen=true;
    return rc;
}

blt_result_t target_game_render(demo9_app_t *app,const UiShell *u,const UiGameAdapter *a)
{return render(app,u,a,NULL,NULL);}
blt_result_t target_game_render_adv(demo9_app_t *app,const UiShell *u,const UiGameAdapter *a,TargetGameAdv *advanced)
{return render(app,u,a,advanced,NULL);}

/* Internal CFL2 entry: policy/ownership wrapper is the public entry. */
blt_result_t target_game_render_clear_selected(demo9_app_t *app,const UiShell *u,const UiGameAdapter *a,bool selected)
{return render(app,u,a,NULL,selected?&app->hardware:NULL);}

/* CFLG internal entry: same paint order, only explicit two Fill + player opt-ins. */
blt_result_t target_game_render_combined_selected(demo9_app_t *app,const UiShell *u,const UiGameAdapter *a,bool selected,TargetGameAdv *advanced)
{return render(app,u,a,advanced,selected?&app->hardware:NULL);}

#include "target_game_sprite.h"
#include "target_global_alpha.h"
#include "bitblt_demo_backends.h"
#include <stdlib.h>
#include <string.h>
#include "target_sprite_round.h"
#include "target_enemy_sizes.inc"
static uint8_t sprite_alpha=255;
static bool sprite_alpha_rotated;
uint8_t target_game_sprite_alpha_value(void){return sprite_alpha;}
TargetBulletSizes *target_game_bullet_size_sink;
static int bullet_size_candidate(unsigned w,unsigned h)
{
    const TargetBulletSizes *s=target_game_bullet_size_sink;
    if((!s&&!target_enemy_size_sink)||!w||!h||w>UINT16_MAX||h>UINT16_MAX)return 0;
    if(target_enemy_size_sink)return 1;
    unsigned area=w*h;
    return !s->min_width||area<(unsigned)s->min_width*s->min_height||
        area>(unsigned)s->max_width*s->max_height;
}
void target_game_bullet_size_sample_rect(int left,int top,unsigned w,unsigned h)
{
    if(!bullet_size_candidate(w,h)||left>=384||top>=448||
       left<=-(int)w||top<=-(int)h)return;
    TargetBulletSizes *s=target_game_bullet_size_sink;unsigned area=w*h;
    if(s){
        if(!s->min_width||area<(unsigned)s->min_width*s->min_height){s->min_width=w;s->min_height=h;}
        if(!s->max_width||area>(unsigned)s->max_width*s->max_height){s->max_width=w;s->max_height=h;}
    }
    target_enemy_size_add(w,h);
}
/* Integer-only binary32 RNE(center-pivot), including odd pivot tie parity.
 * Existing raster conversions are not repeated and fflags/frm stay untouched.
 * Caller first bounds magnitude to<=512, so shift is in[14,24]. */
static int bullet_size_round(uint32_t bits,unsigned pivot)
{
    unsigned exponent=(bits>>23)&255u;
    if(exponent<126u)return -(int)pivot;
    unsigned shift=150u-exponent,sig=(bits&0x7fffffu)|0x800000u;
    unsigned whole=sig>>shift,fraction=sig&((1u<<shift)-1u),half=1u<<(shift-1u);
    int negative=(int)(bits>>31),n=(negative?-(int)whole:(int)whole)-(int)pivot;
    if(fraction>half||(fraction==half&&(n&1)))n+=negative?-1:1;
    return n;
}
void target_game_bullet_size_sample_model(float x,float y,unsigned w,unsigned h)
{
    if(!bullet_size_candidate(w,h))return;
    uint32_t bx,by;memcpy(&bx,&x,4);memcpy(&by,&y,4);
    if((bx&0x7fffffffu)>((bx>>31)?0x42800000u:0x43e00000u)||
       (by&0x7fffffffu)>((by>>31)?0x42800000u:0x44000000u))return;
    target_game_bullet_size_rect(bullet_size_round(bx,w/2),bullet_size_round(by,h/2),w,h);
}
_Alignas(32) static const blt_demo_model_geometry_t sprite_identity16={
    {{65536,0,0,0,65536,0},16,16},0};
static blt_result_t sprite_draw(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,const blt_demo_keyed_runs_t *runs,bool stable)
{
    int left,top;
    if(!cpu||!cpu->fill||!s||!s->pixels)return BLT_ERR_NULL;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(!s->width||!s->height||s->width>64||s->height>64||
       s->pivot_x>s->width||s->pivot_y>s->height)return BLT_ERR_GEOMETRY;
    /* Reject nonfinite/outside maximum 64px extent before cast. */
    if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return BLT_OK;
    left=target_sprite_round_shift(x,s->pivot_x);top=target_sprite_round_shift(y,s->pivot_y);
    target_game_bullet_size_rect(left,top,s->width,s->height);
    if(sprite_alpha<255){
        int l=left<0?0:left,top_clip=top<0?0:top,r=left+s->width,b=top+s->height;
        if(r>384)r=384;if(b>448)b=448;if(l>=r||top_clip>=b)return BLT_OK;
        return target_alpha_sprite(cpu,frame+2u*((unsigned)(top_clip+16)*640u+(unsigned)(l+128)),
            s->pixels,s->width,s->height,(uint16_t)(l-left),(uint16_t)(top_clip-top),
            (uint16_t)(r-l),(uint16_t)(b-top_clip),0xf81f,sprite_alpha,stable&&!sprite_alpha_rotated);
    }
    /* The existing model engine accepts an immutable 16x16 texture directly.
       Capture the already rounded integer center; its viewport clips identically. */
    if(stable&&s->width==16&&s->height==16&&!((uintptr_t)s->pixels&3u)&&
       blt_demo_queue_model_backend(cpu)){
        if(left>=384||top>=448||left+16<=0||top+16<=0)return BLT_OK;
        return blt_demo_queue_model(cpu,frame,s->pixels,&sprite_identity16,
            (float)(left+8),(float)(top+8));
    }
    /* Resolve the CPU destination once per clipped sprite. Other backends,
     * including tracing/fault wrappers, retain the exact row-run fallback. */
    {
        int l=left<0?0:left, t=top<0?0:top;
        int r=left+s->width, b=top+s->height;
        blt_result_t rc;
        if(r>384)r=384;
        if(b>448)b=448;
        if(l>=r||t>=b)return BLT_OK;
        rc=blt_demo_queue_sprite(cpu,
            frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128)),640,
            s->pixels,s->width,s->height,(uint16_t)(l-left),(uint16_t)(t-top),
            (uint16_t)(r-l),(uint16_t)(b-t),0xf81fu,stable);
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
        rc=blt_demo_cpu_keyed_sprite_runs(cpu,
            frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128)),640,
            s->pixels,s->width,s->height,(uint16_t)(l-left),(uint16_t)(t-top),
            (uint16_t)(r-l),(uint16_t)(b-t),0xf81fu,runs);
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
    }
    for(unsigned row=0;row<s->height;++row){
        int dy=top+(int)row;
        if(dy<0||dy>=448)continue;
        for(unsigned col=0;col<s->width;){
            unsigned start=col;
            uint16_t color=s->pixels[row*s->width+col++];
            int l,r;
            while(col<s->width&&s->pixels[row*s->width+col]==color)++col;
            if(color==0xf81fu)continue;
            l=left+(int)start;r=left+(int)col;
            if(l<0)l=0;
            if(r>384)r=384;
            if(l>=r)continue;
            blt_result_t rc=cpu->fill(cpu->ctx,frame+2u*((uint32_t)(dy+16)*640u+(uint32_t)(l+128)),
                                     640,(uint16_t)(r-l),1,color,1);
            if(rc!=BLT_OK)return rc;
        }
    }
    return BLT_OK;
}

blt_result_t target_game_sprite_runs(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,const blt_demo_keyed_runs_t *runs)
{return sprite_draw(cpu,frame,s,x,y,runs,runs!=NULL);}
blt_result_t target_game_sprite_owned(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,const blt_demo_keyed_runs_t *runs)
{return sprite_draw(cpu,frame,s,x,y,runs,true);}

blt_result_t target_game_sprite_batch_begin(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,target_game_sprite_batch_t *batch)
{
    if(!cpu||!cpu->fill||!s||!s->pixels||!batch)return BLT_ERR_NULL;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(!s->width||!s->height||s->width>64||s->height>64||s->pivot_x>s->width||s->pivot_y>s->height)return BLT_ERR_GEOMETRY;
    if(s->width!=16||s->height!=16||((uintptr_t)s->pixels&3u))return BLT_ERR_UNSUPPORTED;
    blt_result_t rc=blt_demo_queue_model_span(cpu,frame,s->pixels,&sprite_identity16,&batch->span);
    if(rc==BLT_OK){batch->count=0;batch->pivot_x=s->pivot_x;batch->pivot_y=s->pivot_y;}
    return rc;
}

blt_result_t target_game_sprite(const blt_demo_backend_t *cpu,uint32_t frame,
                               const target_game_sprite_t *s,float x,float y)
{
    static const target_game_sprite_t *const rom[]={&target_player_art,
        &target_death_art,&target_bullet_orb_art,&target_bullet_diamond_art,
        &target_enemy_art,&target_enemy_heavy_art,&target_bullet_needle_art,
        &target_bullet_teardrop_art,&target_shot_chevron_art,&target_bullet_type10_art};
    static blt_demo_keyed_runs_t *cached[10];
    static unsigned attempted;
    const blt_demo_keyed_runs_t *rows=NULL;
    for(unsigned k=0;k<10;k++)if(s==rom[k]){
        if(blt_demo_queue_backend(cpu))return target_game_sprite_owned(cpu,frame,s,x,y,NULL);
        if(!(attempted&(1u<<k))){
            attempted|=1u<<k;
            blt_demo_keyed_runs_t *candidate=malloc(BLT_DEMO_KEYED_RUN_BYTES(s->width,s->height));
            if(candidate){
                if(blt_demo_keyed_runs_init(candidate,s->pixels,s->width,s->height,0xf81f)==BLT_OK)cached[k]=candidate;
                else free(candidate);
            }
        }
        rows=cached[k];break;
    }
    return target_game_sprite_runs(cpu,frame,s,x,y,rows);
}

#include "target_lastword_boss.inc"

blt_result_t target_game_sprite_with_alpha(const blt_demo_backend_t *cpu,uint32_t frame,
 const target_game_sprite_t *sprite,float x,float y,float angle,unsigned slot,uint8_t alpha,bool rotated)
{
 if(!alpha)return BLT_OK;
 uint8_t previous=sprite_alpha;bool prior_rotated=sprite_alpha_rotated;
 sprite_alpha=alpha;sprite_alpha_rotated=rotated;
 blt_result_t rc=rotated?target_game_sprite_rotated_bullet(cpu,frame,sprite,x,y,angle,slot):
     target_game_sprite_owned(cpu,frame,sprite,x,y,NULL);
 sprite_alpha=previous;sprite_alpha_rotated=prior_rotated;return rc;
}

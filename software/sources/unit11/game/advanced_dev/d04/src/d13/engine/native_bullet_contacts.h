#ifndef NATIVE_BULLET_CONTACTS_H
#define NATIVE_BULLET_CONTACTS_H
#include "playable.h"
#include <math.h>
#ifndef __riscv
#include <fenv.h>
#endif
/* Native movement/cancel creation finishes before the bullet scan. Contact
 * callbacks can award items or mark a miss, but cannot move the player or add
 * cancel regions. The transform driver validates bullet floats before visit. */
typedef struct {float left,top,right,bottom;int empty;} CampaignContactView;
static inline CampaignContactView campaign_contact_view(Game*g){
 CampaignContactView c={0};
 if(isfinite(g->x)&&isfinite(g->y)&&rca_cancel_empty_managed(&g->cancels)){
  c.left=g->x-1.4f;c.top=g->y-1.4f;c.right=g->x+1.4f;c.bottom=g->y+1.4f;c.empty=1;
 }return c;
}
static inline int campaign_contact_outside(const CampaignContactView*c,
 const rb_bullet*b,float full_x,float full_y){
 if(!c->empty)return 0;
 float bx=full_x/2.0f+20.0f,by=full_y/2.0f+20.0f;
 return c->left>b->position.x+bx||c->top>b->position.y+by||
  c->right<b->position.x-bx||c->bottom<b->position.y-by;
}
typedef struct {uint32_t left,top,right,bottom;int valid;} CampaignWideContactView;
static inline uint32_t campaign_contact_ordered(float value){
 union{float f;uint32_t u;}v={value};
 return v.u^((UINT32_C(0)-(v.u>>31))|UINT32_C(0x80000000));
}
/* Native r6bt sprite_metrics.inc has collision dimensions <=24. Its largest
 * contact margin is therefore32. Expand it by2^-10, exceeding both rounded
 * additions' error over the accepted4096 coordinate range. This broad test
 * can only confirm an original outside result; all other cases keep it.
 * Separate from CampaignContactView so other stage owners stay unchanged. */
static inline CampaignWideContactView campaign_contact_wide(const CampaignContactView*c){
 CampaignWideContactView w={0};unsigned nearest=0;
#if defined(__riscv_flen)
 unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));nearest=mode==0;
#elif !defined(__riscv)
 nearest=fegetround()==FE_TONEAREST;
#endif
 if(c->empty&&nearest&&fabsf(c->left)<=4096&&fabsf(c->top)<=4096&&
    fabsf(c->right)<=4096&&fabsf(c->bottom)<=4096){
  const float margin=32.0f+0x1p-10f;
  w.left=campaign_contact_ordered(c->left-margin);w.top=campaign_contact_ordered(c->top-margin);
  w.right=campaign_contact_ordered(c->right+margin);w.bottom=campaign_contact_ordered(c->bottom+margin);w.valid=1;
 }return w;
}
static inline int campaign_contact_wide_outside(const CampaignWideContactView*w,const rb_bullet*b){
 if(!w->valid)return 0;
 uint32_t x=campaign_contact_ordered(b->position.x),y=campaign_contact_ordered(b->position.y);
 return x<w->left||y<w->top||x>w->right||y>w->bottom;
}
/* Positive sprite extents always overlap the playfield when their center is
 * inside it. Unsigned binary32 comparisons accept positive zero through the
 * exact upper bound; negative zero and every other case keep the full test. */
static inline int campaign_bullet_center_in_playfield(const rb_bullet*b){
 union{float f;uint32_t u;}x={b->position.x},y={b->position.y};
 return x.u<=UINT32_C(0x43c00000)&&y.u<=UINT32_C(0x43e00000);
}
#endif

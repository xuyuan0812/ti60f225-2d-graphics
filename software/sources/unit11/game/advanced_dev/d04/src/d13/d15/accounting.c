#include "accounting.h"
#include <math.h>
#include <limits.h>
#include <string.h>
/* Only native managed writers use this view. Raw geometry/activation changes
 * require invalidate; hits and deactivations do not change candidate order. */
static const RcaCancelPool *cancel_view_pool;
static unsigned cancel_view_count,cancel_view_invalid;
static unsigned char cancel_view_index[RCA_CANCEL_CAPACITY];
static unsigned char cancel_view_bad[RCA_CANCEL_CAPACITY];
#include "cancel_spatial_index.inc"
void rca_cancel_view_invalidate(void){cancel_view_pool=NULL;}
static void managed_prepare(const RcaCancelPool *);
static int managed_cancel_at(RcaVec,RcaCancelPool *,int *);
static int solo_h(int t){return t>=4 && !(t&1);}
static int solo_y(int t){return t>=4 && (t&1);}
int rca_bullet_size(int type,float *v){
 static const unsigned char sizes[21]={4,6,4,6,4,4,4,10,5,8,24,4,4,4,8,8,4,4,5,5,5};
 if(!v||type<0||type>=21)return 0;
 *v=sizes[type];return 1;
}
int rca_gauge_init(RcaGauge *g,int t){
 if(!g||t<0||t>11)return 0;
 memset(g,0,sizeof *g);g->shot_type=t;
 g->human_limit=-10000;g->human_extreme=-8000;g->human_tint=-2000;
 g->youkai_limit=10000;g->youkai_extreme=8000;g->youkai_tint=2000;
 if(t==3||t==10){g->human_limit=-5000;g->human_extreme=-3000;}
 if(t==10){g->youkai_limit=5000;g->youkai_extreme=3000;}
 else if(t!=3&&solo_h(t)){g->youkai_limit=2000;g->youkai_tint=2001;}
 else if(t!=3&&solo_y(t)){g->human_limit=-2000;g->human_tint=-2001;}
 return 1;
}
void rca_gauge_add(RcaGauge *g,int d,int force){
 int64_t n;if(!g||(g->bomb&&!force))return;n=(int64_t)g->gauge+d;
 g->gauge=n<g->human_limit?g->human_limit:n>g->youkai_limit?g->youkai_limit:(int)n;
}
int rca_extreme_human(const RcaGauge *g){return g&&g->gauge<=g->human_extreme;}
int rca_extreme_youkai(const RcaGauge *g){return g&&g->gauge>=g->youkai_extreme;}
int rca_gauge_tick(RcaGauge *g,int dialog,int transition,int shot,int focus,float mul){
 int d=0;
 if(!g||!isfinite(mul)||mul<0||mul>1000||g->ramp<0||g->delay<0)return 0;
 if(dialog||transition<30||g->bomb)return 1;
 if(shot>=0){if(g->delay>0)--g->delay;else{
 d=g->ramp>300?21:(int)((float)g->ramp/15.0f);if(!focus)d=-d;
 rca_gauge_add(g,(int)((float)d*mul),0);if(g->ramp<INT_MAX)++g->ramp;}}
 else {if(g->delay>=4)g->ramp=0;if(g->delay>=30){
 if(g->gauge>=-9&&g->gauge<=9)g->gauge=0;
 else {d=rca_extreme_youkai(g)?-5:g->gauge>=g->youkai_tint?-3:g->gauge>0?-2:
 g->gauge>g->human_tint?2:!rca_extreme_human(g)?3:5;
 rca_gauge_add(g,(int)((float)d*mul),0);}}
 else ++g->delay;}
 return 1;
}
RcaGrazeReward rca_award_graze(RcaGauge *g,int youkai,int boss,int spell,int suppress){
 RcaGrazeReward r={0,0,0};if(!g)return r;
 if(!g->bomb){r.graze_delta=rca_extreme_human(g)?3:g->gauge<=g->human_tint?2:1;
 if(g->graze_stage<99999)g->graze_stage+=(unsigned)r.graze_delta;
 if(g->graze_total<999999)g->graze_total+=(unsigned)r.graze_delta;}
 r.score=g->gauge>=g->youkai_tint?4000:2000;
 if(youkai)rca_gauge_add(g,100,0);
 if((!solo_h(g->shot_type)||g->shot_type==10)&&boss&&rca_extreme_youkai(g)){
 r.apex_requests=1;if(!suppress&&spell)r.apex_requests+=solo_y(g->shot_type)?1:2;}
 return r;
}
static int validvec(RcaVec p){return isfinite(p.x)&&isfinite(p.y);}
__attribute__((always_inline)) inline int rca_player_valid(const RcaPlayer*p){return p&&validvec(p->position)&&isfinite(p->hurt_half)&&isfinite(p->graze_half)&&p->hurt_half>=0&&p->graze_half>=0;}
int rca_player_contact_can_kill(const RcaPlayer*p){return rca_player_valid(p)&&p->state==0;}
static int cancel_at(RcaVec p,RcaCancel *r,size_t n,int *type){
 size_t i;for(i=0;i<n;i++)if(r[i].active){float x=p.x-r[i].center.x,y=p.y-r[i].center.y;
 int hit=0;if(r[i].radius!=0)hit=x*x+y*y<r[i].radius*r[i].radius;
 else if(r[i].angle!=0){float c=cosf(-r[i].angle),s=sinf(-r[i].angle);
 float xx=x*c-y*s,yy=x*s+y*c;hit=-r[i].size.x/2<=xx&&xx<=r[i].size.x/2&&-r[i].size.y/2<=yy&&yy<=r[i].size.y/2;}
 else hit=r[i].center.x-r[i].size.x/2<=p.x&&p.x<=r[i].center.x+r[i].size.x/2&&r[i].center.y-r[i].size.y/2<=p.y&&p.y<=r[i].center.y+r[i].size.y/2;
 if(hit){r[i].hits++;*type=r[i].item_type;return 1;}}
 return 0;
}
static int overlaps(RcaVec a,float half,RcaVec b,float bx,float by){
 return !(a.x-half>b.x+bx||a.y-half>b.y+by||a.x+half<b.x-bx||a.y+half<b.y-by);
}
static RcaCollision bullet_after_validation(RcaBullet *b,const RcaPlayer *p,int cancel,int type){
 RcaCollision o={0,0,0,0,0,-1,0};
 o.valid=1;if(b->disabled)return o;
 if(!cancel&&!b->grazed&&b->age>=16){
 if(p->state==1||p->state==2)return o;
 if(!overlaps(p->position,p->graze_half,b->position,b->full_x/2+20,b->full_y/2+20))return o;
 o.graze=1;b->grazed=1;
 /* Source invokes cancellation a second time on graze success. Static regions
    cannot change between these two calls, so the unsuccessful repeat is omitted. */
 }
 if(cancel){if(!b->cancel_immune){o.despawn=1;if(type>=0){o.cancel_type=type==9?7:type;o.cancel_count=type==9?2:1;}}return o;}
 if(overlaps(p->position,p->hurt_half,b->position,b->full_x/2,b->full_y/2)){
 o.hit=1;o.die=rca_player_contact_can_kill(p);o.despawn=1;}
 return o;
}
RcaCollision rca_bullet_step(RcaBullet *b,const RcaPlayer *p,RcaCancel *regions,size_t n){
 RcaCollision o={0,0,0,0,0,-1,0};int type=6;size_t i;
 if(!b||!rca_player_valid(p)||(!regions&&n)||!validvec(b->position)||
 !isfinite(b->full_x)||!isfinite(b->full_y)||b->full_x<0||b->full_y<0||b->age<0)return o;
 for(i=0;i<n;i++)if(regions[i].active&&(!validvec(regions[i].center)||!validvec(regions[i].size)||
 !isfinite(regions[i].radius)||!isfinite(regions[i].angle)||regions[i].radius<0||regions[i].size.x<0||regions[i].size.y<0))return o;
 int cancelled=b->disabled?0:cancel_at(b->position,regions,n,&type);
 return bullet_after_validation(b,p,cancelled,type);
}
static void managed_prepare(const RcaCancelPool *pool){
 if(cancel_view_pool==pool)return;
 cancel_view_count=0;cancel_view_invalid=0;
 for(unsigned i=0;i<RCA_CANCEL_CAPACITY;i++)if(pool->region[i].active){
  const RcaCancel *r=&pool->region[i];
  unsigned bad=!validvec(r->center)||!validvec(r->size)||!isfinite(r->radius)||
   !isfinite(r->angle)||r->radius<0||r->size.x<0||r->size.y<0;
  cancel_view_index[cancel_view_count]=(unsigned char)i;
  cancel_view_bad[cancel_view_count++]=(unsigned char)bad;cancel_view_invalid|=bad;
 }
 cancel_spatial_prepare(pool);cancel_view_pool=pool;
}
static int managed_cancel_at(RcaVec position,RcaCancelPool *pool,int *type){
 ++rca_spatial_index_queries;managed_prepare(pool);
 const CancelSpatialCell*cell=cancel_spatial_query(position);
 if(cell){
  ++rca_spatial_index_uses;
  unsigned count=cell->count;
  for(unsigned n=0;n<count;n++)if(cancel_at(position,&pool->region[cell->index[n]],1,type))return 1;
  return 0;
 }
 for(unsigned i=0;i<cancel_view_count;i++)
  if(cancel_at(position,&pool->region[cancel_view_index[i]],1,type))return 1;
 return 0;
}
__attribute__((always_inline)) inline int rca_cancel_empty_managed(const RcaCancelPool *pool){
 if(!pool)return 0;
 managed_prepare(pool);return cancel_view_count==0;
}
RcaCollision rca_bullet_step_managed(RcaBullet *b,const RcaPlayer *p,RcaCancelPool *pool){
 if(!pool)return rca_bullet_step(b,p,NULL,1);
 RcaCollision o={0,0,0,0,0,-1,0};int type=6;
 if(!b||!rca_player_valid(p)||!validvec(b->position)||!isfinite(b->full_x)||
  !isfinite(b->full_y)||b->full_x<0||b->full_y<0||b->age<0)return o;
 managed_prepare(pool);
 if(cancel_view_invalid)for(unsigned i=0;i<cancel_view_count;i++)
  if(cancel_view_bad[i]&&pool->region[cancel_view_index[i]].active)return o;
  int cancelled=b->disabled||!cancel_view_count?0:managed_cancel_at(b->position,pool,&type);
 return bullet_after_validation(b,p,cancelled,type);
}
int rca_damage_drain(const RcaGauge *g,int *a,int behavior){
 int threshold,count;if(!g||!a||*a<0)return -1;threshold=solo_h(g->shot_type)?27:40;
 count=*a/threshold;*a%=threshold;return rca_extreme_human(g)&&behavior<0?count:0;
}
int rca_damage_end(int *a,int damage){int d=damage>50?50:damage;if(!a||*a<0||damage<0||*a>INT_MAX-d)return 0;*a+=d;return 1;}
int rca_death_orbs(const RcaGauge *g,int suppress){return !suppress&&(rca_extreme_human(g)||rca_extreme_youkai(g));}
int rca_chain_child_orbs(int t,int n){if(t<0||t>11||n<1)return -1;return solo_y(t)?(n>=10?26:n*2+6):solo_h(t)?(n>=4?40:n*6+16):(n>=8?26:n*2+10);}
int rca_complete(uint32_t mask,uint32_t failed){return (mask&RCA_ALL)==RCA_ALL&&!failed;}

void rca_cancel_init(RcaCancelPool *p){if(p){rca_cancel_view_invalidate();memset(p,0,sizeof *p);}}
int rca_cancel_circle(RcaCancelPool *p,RcaVec center,float radius,float growth,int lifetime,int type){
 int i;if(!p||!validvec(center)||!isfinite(radius)||radius<0||!isfinite(growth))return -1;
 rca_cancel_view_invalidate();for(i=0;i<191;i++)if(!p->region[i].active)break;
 memset(&p->region[i],0,sizeof p->region[i]);p->region[i].active=1;
 p->region[i].center=center;p->region[i].radius=radius;p->region[i].radius_growth=growth;
 p->region[i].lifetime=lifetime;p->region[i].item_type=type;return i;
}
int rca_cancel_tick(RcaCancelPool *p){
 int i;if(!p)return 0;rca_cancel_view_invalidate();
 /* Validate before mutating. Source also updates inactive slots with lifetime>=0. */
 for(i=0;i<192;i++){RcaCancel *r=&p->region[i];if(r->lifetime>=0&&
 (!isfinite(r->radius+r->radius_growth)||!isfinite(r->size.x+r->size_growth.x)||!isfinite(r->size.y+r->size_growth.y)))return 0;}
 for(i=0;i<192;i++){RcaCancel *r=&p->region[i];if(r->lifetime<0)continue;
 --r->lifetime;r->radius+=r->radius_growth;r->size.x+=r->size_growth.x;r->size.y+=r->size_growth.y;
 if(r->lifetime<=0)r->active=0;}return 1;
}
RcaCollision rca_spawn_cancel(RcaVec pos,int immune,int *latched,int *shared,int finished,RcaCancelPool *p){
 RcaCollision o={0,0,0,0,0,-1,0};if(!p||!latched||!shared||!validvec(pos))return o;
 o.valid=1;if(!immune&&cancel_at(pos,p->region,192,shared))*latched=1;
 if(finished&&*latched){if(*shared>=0){o.cancel_type=*shared==9?7:*shared;o.cancel_count=*shared==9?2:1;}}
 return o;
}
RcaCollision rca_spawn_cancel_managed(RcaVec pos,int immune,int *latched,int *shared,int finished,RcaCancelPool *p){
 RcaCollision o={0,0,0,0,0,-1,0};if(!p||!latched||!shared||!validvec(pos))return o;
 o.valid=1;if(!immune&&managed_cancel_at(pos,p,shared))*latched=1;
 if(finished&&*latched){if(*shared>=0){o.cancel_type=*shared==9?7:*shared;o.cancel_count=*shared==9?2:1;}}
 return o;
}
int rca_clear_cancel_managed(RcaCancelPool *p,RcaVec pos,int repeats,int *shared){
 int result=0;if(!p||!shared||!validvec(pos)||(repeats!=1&&repeats!=2))return -1;
 for(int i=0;i<repeats;i++)result=managed_cancel_at(pos,p,shared);
 return result;
}
int rca_chain_child(RcaChain *c,RcaVec pos,RcaCancelPool *p,RcaScatterEmit emit,void *ctx){
 int count,i;if(!c||!p||!emit||!validvec(pos)||c->current_parent_count<0)return 0;
 /* j can become zero after a previous child during a bomb. */
 count=c->current_parent_count==0?(solo_y(c->shot_type)?6:solo_h(c->shot_type)?16:10):rca_chain_child_orbs(c->shot_type,c->current_parent_count);
 if(count<0)return 0;
 if(c->bomb)c->current_parent_count/=3;
 if(rca_cancel_circle(p,pos,32,2,8,c->parent_is_boss?7:9)<0)return 0;
 for(i=0;i<count;i++)if(!emit(ctx,pos,(float)count*2,3))return 0;
 return 1;
}
int rca_chain_parent(int children,RcaVec pos,RcaCancelPool *p,RcaScatterEmit emit,void *ctx,int *timer){
 int i;if(children<0||children>INT_MAX/2||!p||!emit||!timer||!validvec(pos))return 0;
 for(i=0;i<2*children;i++)if(!emit(ctx,pos,128,1))return 0;
 if(rca_cancel_circle(p,pos,32,1,16,7)<0)return 0;
 *timer=0;return 1;
}
int rca_chain_attached(RcaGauge *g,RcaVec pos,RcaDirectEmit emit,void *ctx,int *timer){
 if(!g||!emit||!timer||!validvec(pos))return 0;
 rca_gauge_add(g,-g->gauge/12,0);g->ramp=0;g->delay=30;*timer=50;
 return emit(ctx,pos,1);
}

int rca_cancel_rect(RcaCancelPool *p,RcaVec center,RcaVec size,int type,int lifetime){
 int i;if(!p||!validvec(center)||!validvec(size)||size.x<0||size.y<0)return -1;
 rca_cancel_view_invalidate();for(i=0;i<191;i++)if(!p->region[i].active)break;
 memset(&p->region[i],0,sizeof p->region[i]);p->region[i].active=1;p->region[i].center=center;
 p->region[i].size=size;p->region[i].item_type=type;p->region[i].lifetime=lifetime;return i;
}

int rca_clear_cancel(RcaCancelPool *p,RcaVec pos,int repeats,int *shared){
 int result=0,i;if(!p||!shared||!validvec(pos)||(repeats!=1&&repeats!=2))return -1;
 for(i=0;i<repeats;i++)result=cancel_at(pos,p->region,192,shared);
 return result;
}

unsigned rca_despawn_calls(int type,int color){
 if(type<0||type>20||color<0||color>15)return 0;
 return type==10?16:12;
}
int rca_despawn_done(int type,int color,unsigned calls,int paused,int interrupt){
 unsigned end=rca_despawn_calls(type,color);if(!end||paused||interrupt)return -1;
 return calls>=end-1;
}

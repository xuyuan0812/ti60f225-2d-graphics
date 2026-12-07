#include "../d25/road.h"
#include <math.h>
#include <string.h>
#include <limits.h>
static rr_world *indexed_world;
static uint32_t actor_bits[(RR_CAPACITY+31)/32];
void rr_index_enable(rr_world *w){
 indexed_world=w;memset(actor_bits,0,sizeof actor_bits);
 if(w)for(unsigned i=0;i<RR_CAPACITY;i++)if(w->actors[i].active)actor_bits[i>>5]|=UINT32_C(1)<<(i&31);
}
void rr_index_forget(rr_world *w){if(indexed_world==w){indexed_world=NULL;memset(actor_bits,0,sizeof actor_bits);}}
void rr_index_mark(rr_world *w,unsigned i){
 if(w==indexed_world&&i<RR_CAPACITY){uint32_t bit=UINT32_C(1)<<(i&31);
  if(w->actors[i].active)actor_bits[i>>5]|=bit;else actor_bits[i>>5]&=~bit;
 }
}
unsigned rr_index_next(const rr_world *w,unsigned start){
 if(!w)return RR_CAPACITY;
 if(w==indexed_world){
  while(start<RR_CAPACITY){
   unsigned word=start>>5;uint32_t bits=actor_bits[word]&(UINT32_MAX<<(start&31));
   if(bits){unsigned k=(word<<5)+(unsigned)__builtin_ctz(bits);
    if(k>=RR_CAPACITY)return RR_CAPACITY;
    if(w->actors[k].active)return k;
    start=k+1;
   }else start=(word+1)<<5;
  }return RR_CAPACITY;
 }
 while(start<RR_CAPACITY&&!w->actors[start].active)++start;
 return start;
}
static int vecok(rm_vec p){return isfinite(p.x)&&isfinite(p.y);}
static void event(rr_world*w,const rr_actor*a,int e,int r){if(w->event)w->event(w->context,a,e,r);}
int rr_init(rr_world*w,const rr_profile*p,unsigned n,int rank){
 if(!w||!p||!n||n>RR_PROFILES||rank<8||rank>16)return 0;
 for(unsigned i=0;i<n;i++){
  const rr_profile*q=p+i;
  if((unsigned)q->kind>RR_UNSUPPORTED_KIND||q->children>4||(q->children&&q->child_profile>=n)||
     !isfinite(q->entry_angle)||!isfinite(q->entry_speed)||!isfinite(q->retreat_angle)||
     !isfinite(q->retreat_speed)||!isfinite(q->approach_fraction)||!isfinite(q->feedback)||
     !isfinite(q->acceleration)||!isfinite(q->random_angle_scale)||
     !isfinite(q->orbit_angular_speed)||!isfinite(q->orbit_radial_speed)||
     !isfinite(q->child_angles[0])||!isfinite(q->child_angles[1])||!isfinite(q->child_angles[2])||!isfinite(q->child_angles[3])||
     q->entry_duration>16777216||q->orbit_expand_ticks>16777216)return 0;
 }
 rr_index_forget(w);memset(w,0,sizeof *w);w->profiles=p;w->profile_count=n;w->rank=rank;
 w->diagnostics=RR_DIAG_NO_PROJECTILES|RR_DIAG_NO_DAMAGE|RR_DIAG_RANK_HOST_OWNED;return 1;
}
rr_actor*rr_find(rr_world*w,uint32_t id){if(w&&id)for(unsigned i=rr_index_next(w,0);i<RR_CAPACITY;i=rr_index_next(w,i+1))if(w->actors[i].id==id)return w->actors+i;return 0;}
int rr_set_rank(rr_world*w,int rank,int subrank){if(!w||rank<8||rank>16||subrank<0||subrank>=100)return 0;w->rank=rank;w->subrank=subrank;return 1;}
int rr_rank_interval(const rr_world*w,int base){if(!w||base<0||base>INT_MAX/32)return -1;int a=base/5;return base+a+(w->rank*(-2*a))/32;}
int rr_remove(rr_world*w,uint32_t id,rr_reason why){
 rr_actor*a=rr_find(w,id);if(!a||(unsigned)why>RR_PARENT_RETREAT)return 0;
 event(w,a,4,why); /* v7 pre-detach source reward hook; old directories untouched */
 for(unsigned i=rr_index_next(w,0);i<RR_CAPACITY;i=rr_index_next(w,i+1)){
  rr_actor*c=w->actors+i;if(c->active&&c->parent==id){c->parent=0;c->motion.offset=a->motion.position;c->pending=1;c->pending_reason=why==RR_DEATH?RR_PARENT_DEATH:RR_PARENT_RETREAT;}
 }
 event(w,a,RR_EVENT_REMOVE,why);a->active=0;rr_index_mark(w,(unsigned)(a-w->actors));++w->removed[why];return 1;
}
static int run(rr_world*w,rr_actor*a,int initial);
static uint32_t spawn(rr_world*w,unsigned p,rm_vec pos,unsigned mirror,unsigned hp,uint32_t parent,float angle){
 if(!w||w->error)return 0;
 if(p>=w->profile_count||!vecok(pos)||!vecok(w->player)||mirror>1||hp==0||hp>65535||!isfinite(angle)||w->next_id==UINT32_MAX||w->spawned==UINT32_MAX){w->error=RR_BAD_INPUT;return 0;}
 if(w->profiles[p].kind==RR_UNSUPPORTED_KIND){w->error=RR_UNSUPPORTED;return 0;}
 unsigned i;for(i=0;i<RR_CAPACITY&&w->actors[i].active;i++);if(i==RR_CAPACITY){if(w->pool_dropped==UINT32_MAX)w->error=RR_BAD_INPUT;else ++w->pool_dropped;return 0;}
 rr_actor*a=w->actors+i;memset(a,0,sizeof *a);a->id=++w->next_id;a->active=1;rr_index_mark(w,i);a->profile=(uint16_t)p;a->hp=(uint16_t)hp;a->spawn_position=pos;a->inherited_angle=angle;
 rm_init(&a->motion,pos,(rm_vec){0,0},mirror);
 /* Original child RunEcl occurs BEFORE inherited offset/parent flags are set. */
 if(!run(w,a,1)){a->active=0;rr_index_mark(w,i);return 0;}
 a->parent=parent;if(parent){rr_actor*m=rr_find(w,parent);if(!m){w->error=RR_BAD_INPUT;a->active=0;rr_index_mark(w,i);return 0;}a->motion.offset=m->motion.position;a->motion.world=(rm_vec){a->motion.position.x+m->motion.position.x,a->motion.position.y+m->motion.position.y};}
 ++w->spawned;event(w,a,RR_EVENT_SPAWN,0);return a->id;
}
uint32_t rr_spawn(rr_world*w,unsigned p,rm_vec pos,unsigned mirror,unsigned hp){return spawn(w,p,pos,mirror,hp,0,0);}
static int run(rr_world*w,rr_actor*a,int initial){
 if(a->age==UINT32_MAX){w->error=RR_BAD_INPUT;return 0;}
 const rr_profile*p=w->profiles+a->profile;rm_motion*m=&a->motion;uint32_t t=a->age;int ok=1;
 m->world=(rm_vec){m->position.x+m->offset.x,m->position.y+m->offset.y};
 if(t==0){
  switch(p->kind){
   case RR_HOLD:ok=rm_move_direction(m,(int)p->entry_duration,4,p->entry_angle,p->entry_speed);break;
   case RR_APPROACH:{rm_vec target={m->world.x+(w->player.x-m->world.x)*p->approach_fraction,m->world.y+(w->player.y-m->world.y)*p->approach_fraction};ok=rm_move_to(m,(int)p->entry_duration,4,target);break;}
   case RR_CROSS:{float value;if(!w->rng){w->error=RR_MISSING_RNG;return 0;}if(w->rng_calls==UINT32_MAX){w->error=RR_BAD_INPUT;return 0;}if(!w->rng(w->context,&value)||!isfinite(value)||value< -1||value>1){w->error=RR_BAD_INPUT;return 0;}++w->rng_calls;ok=rm_set_polar(m,value*p->random_angle_scale+p->entry_angle,p->entry_speed);break;}
   case RR_UNSUPPORTED_KIND:w->error=RR_UNSUPPORTED;return 0;
   case RR_ORBIT:a->allow_offscreen=1;ok=rm_orbit(m,(int)p->orbit_expand_ticks,m->position,a->inherited_angle,0,p->orbit_angular_speed,p->orbit_radial_speed);break;
  }
 }
 if(p->kind==RR_APPROACH&&t<p->feedback_ticks){
  rm_vec adjust={((w->player.x-a->spawn_position.x)*p->approach_fraction-m->delta.x)*p->feedback,((w->player.y-a->spawn_position.y)*p->approach_fraction-m->delta.y)*p->feedback};ok=ok&&rm_adjust_delta(m,adjust);
 }
 if(p->kind==RR_ORBIT&&t==p->orbit_expand_ticks)ok=ok&&rm_orbit(m,6000,m->origin,m->orbit_angle,m->orbit_radius,p->orbit_angular_speed,0);
 if(p->children&&t==p->child_tick){
  for(unsigned i=0;i<p->children;i++){spawn(w,p->child_profile,(rm_vec){0,0},0,p->child_hp,a->id,p->child_angles[i]);if(w->error)return 0;}
  event(w,a,RR_EVENT_CHILDREN,0);
 }
 if((p->kind==RR_HOLD||p->kind==RR_APPROACH)&&t==p->retreat_tick){
  float angle=p->retreat_angle;
  if(p->kind==RR_APPROACH){float aimed;if(!w->aim){w->error=RR_MISSING_AIM;return 0;}if(!w->aim(w->context,m->world,w->player,&aimed)||!isfinite(aimed)){w->error=RR_BAD_INPUT;return 0;}angle=aimed+p->retreat_angle;}
  ok=ok&&rm_set_polar(m,angle,p->retreat_speed);
  if(p->kind==RR_APPROACH)ok=ok&&rm_set_acceleration(m,p->acceleration,0);
  event(w,a,RR_EVENT_RETREAT,0);
 }
 if(p->terminate_tick&&t==p->terminate_tick){rr_remove(w,a->id,RR_SCRIPT_END);return 1;}
 if(!ok||!rm_tick(m,initial)){w->error=RR_ARITHMETIC;return 0;}
 ++a->age;return 1;
}
void rr_step_actor(rr_world*w,unsigned i){
 if(!w||w->error||i>=RR_CAPACITY)return;
 rr_actor*a=w->actors+i;if(!a->active)return;
 if(a->pending){rr_remove(w,a->id,a->pending_reason);return;}
 if(!run(w,a,0)||!a->active)return;
 if(a->parent){rr_actor*m=rr_find(w,a->parent);if(!m){w->error=RR_BAD_INPUT;return;}a->motion.offset=m->motion.position;}
 a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
 int inside=w->bounds?w->bounds(w->context,a):-1;
 if(inside<0)w->diagnostics|=RR_DIAG_NO_BOUNDS;else if(inside)a->seen=1;else if(a->seen&&!a->allow_offscreen)rr_remove(w,a->id,RR_RETREAT);
}
void rr_step(rr_world*w){if(!w||w->error)return;for(unsigned i=0;i<RR_CAPACITY;i++)rr_step_actor(w,i);++w->tick;}

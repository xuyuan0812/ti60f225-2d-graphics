#include "option_targeting.h"
#include "../d26/shared_time.h"
#include <math.h>
#include <string.h>
#define PI 3.14159265358979323846f
static void clear(OtState*s){if(s->target)++s->clears;s->target=0;}
void ot_init(OtState*s){memset(s,0,sizeof *s);s->focus=-1;s->timer_previous=-999;}
void ot_focus(OtState*s,int focus){
 focus=!!focus;
 if(s->focus!=focus){
  s->focus_frames=0;
  if(focus){ /* Player.cpp643-665 memset option, not the player target */
   s->lifecycle=OT_INITIALIZING;s->behavior=OT_FOLLOWING;s->timer=0;s->timer_fraction=0;s->timer_previous=-999;s->callback=1;
   s->position=(OtVec){0,0};s->velocity=(OtVec){0,0};
  }else if(s->lifecycle!=OT_INACTIVE&&s->lifecycle!=OT_EXITING){s->lifecycle=OT_EXITING;s->timer=0;s->timer_fraction=0;s->timer_previous=-999;}
 }else ++s->focus_frames;
 if(s->focus_frames>=7)s->youkai=focus;
 s->focus=focus;
}
void ot_remove(OtState*s,uint32_t id){if(s->target==id)clear(s);}
void ot_candidate(OtState*s,const OtEnemy*e,const OtEnemy*t,float px,int bomb){
 if(!e->active){ot_remove(s,e->id);return;}
 if(!e->eligibility_known){++s->unknown_candidates;return;}
 if(e->no_sprite||e->hide_primary||e->youkai_aligned||(e->no_damage_during_stop&&bomb)||!e->accepts_damage||e->attached)return;
 if(fabsf(e->world.x-px)<64.0f&&(!s->target||(t&&t->id==s->target&&t->active&&t->position.y>e->world.y))){
  if(s->target!=e->id)++s->acquisitions;
  s->target=e->id;
 }
}
static void move(OtState*s,OtVec goal){
 if(goal.y<32)goal.y=32;
 OtVec delta={(goal.x-s->position.x)/16,(goal.y-s->position.y)/16};
 s->velocity.x+=(delta.x-s->velocity.x)*.2f;s->velocity.y+=(delta.y-s->velocity.y)*.2f;
 s->position.x+=s->velocity.x;s->position.y+=s->velocity.y;
 if(fabsf(s->velocity.x)<.05f)s->velocity.x=0;
}
static void follow(OtState*s,OtVec p,int shot_timer){
 p.y-=96;move(s,p);
 if(shot_timer>=0&&s->target&&s->timer>=10)s->behavior=OT_TRACKING;
 else clear(s);
}
void ot_update(OtState*s,OtVec p,int shot_timer,int fire,const OtEnemy*t){ot_update_dt(s,p,shot_timer,fire,t,1);}
void ot_update_dt(OtState*s,OtVec p,int shot_timer,int fire,const OtEnemy*t,float dt){
 if(!s||!rst_rate_valid(dt))return;
 if(s->target&&(!t||!t->active||t->id!=s->target))clear(s);
 if(!s->callback)return;
 switch(s->lifecycle){
 case OT_INITIALIZING:s->position=p;s->position.y=fmaxf(32,p.y-96);s->lifecycle=OT_ACTIVE;clear(s);break;
 case OT_ACTIVE:
  switch(s->behavior){
  case OT_FOLLOWING:follow(s,p,shot_timer);if(s->velocity.x<0)s->behavior=OT_LEFT;else if(s->velocity.x>0)s->behavior=OT_RIGHT;break;
  case OT_LEFT:follow(s,p,shot_timer);if(s->velocity.x==0)s->behavior=OT_FOLLOWING;else if(s->velocity.x>0)s->behavior=OT_RIGHT;break;
  case OT_RIGHT:follow(s,p,shot_timer);if(s->velocity.x==0)s->behavior=OT_FOLLOWING;else if(s->velocity.x<0)s->behavior=OT_LEFT;break;
  case OT_TRACKING:
   if(s->target){OtVec goal=t->world;goal.y+=32;move(s,goal);}
   if((shot_timer<0&&!fire)||!s->target){clear(s);s->behavior=OT_FOLLOWING;}break;
  }
  break;
 case OT_EXITING:if(s->timer>16){s->lifecycle=OT_INACTIVE;s->callback=0;}break;
 }
 /* original enters outer callback block before callback nulls itself */
 s->timer_previous=s->timer;(void)rst_tick(&s->timer,&s->timer_fraction,dt);
}
void ot_birth(const OtState*s,const OtEnemy*t,OtVec o,float angle,float speed,OtVec*v,float*out){
 if(s->target&&t&&t->active&&t->id==s->target){
  float dx=t->position.x-o.x,dy=t->position.y-o.y;
  /* VectorAngle delegates CRT atan2; +0,+0 returns +0, unlike AngleToPoint. */
  float a=atan2f(dy,dx);
  angle=a+(angle+PI/2);
  while(angle>PI)angle-=2*PI;
  while(angle< -PI)angle+=2*PI;
  speed*=1.5f;
 }
 v->x=cosf(angle)*speed;v->y=sinf(angle)*speed;if(out)*out=angle;
}

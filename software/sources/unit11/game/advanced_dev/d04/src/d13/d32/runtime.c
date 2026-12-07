#include "runtime.h"
#include <string.h>
#include <limits.h>
static void emit(rs_state *s,rs_trace_kind k,rs_handle id,unsigned detail,unsigned lane,uint16_t behavior){
 rs_trace t; if(!s->trace)return; memset(&t,0,sizeof t);t.kind=k;t.entity=id;t.detail=(uint8_t)detail;
 t.wall_tick=s->wall_tick;t.lane=(uint8_t)lane;t.lane_tick=lane<RS_LANES?s->lanes[lane].tick:0;t.behavior=behavior;s->trace(s->context,&t);
}
static int valid(const rs_event *e,size_t n){
 size_t i;if(n>RS_EVENTS_PER_LANE||(!e&&n))return 0;if(!n)return 1;
 for(i=0;i<n;i++){
  if((i&&e[i].tick<e[i-1].tick)||e[i].tick==UINT32_MAX||e[i].op<RS_SPAWN||e[i].op>RS_END)return 0;
  if(e[i].op==RS_END&&i!=n-1)return 0;
  if((e[i].op==RS_WAIT_EVENT||e[i].op==RS_PUBLISH_EVENT)&&e[i].value>INT32_MAX)return 0;
  if(e[i].op==RS_WAIT_BOSS_EMPTY&&e[i].argument>=RS_BOSSES)return 0;
  if((e[i].op==RS_WAIT_EDGE||e[i].op==RS_EMIT_EDGE)&&e[i].argument>=RS_EDGES)return 0;
 }
 return e[n-1].op==RS_END;
}
int rs_init(rs_state *s,const rs_event *a,size_t na,const rs_event *b,size_t nb,uint8_t diff){
 unsigned i;
 if(!s||!diff||(diff&(diff-1))||!valid(a,na)||!valid(b,nb))return 0;
 memset(s,0,sizeof *s);s->difficulty_bit=diff;s->next_id=1;for(i=0;i<RS_EVENT_SLOTS;i++)s->event_slots[i]=-1;
 s->lanes[0].events=a;s->lanes[0].count=na;s->lanes[0].ended=(uint8_t)!na;
 s->lanes[1].events=b;s->lanes[1].count=nb;s->lanes[1].ended=(uint8_t)!nb;return 1;
}
rs_enemy *rs_find(rs_state *s,rs_handle h){unsigned i;if(!s||!h)return NULL;for(i=0;i<RS_ENEMIES;i++)if(s->enemies[i].active&&s->enemies[i].id==h)return &s->enemies[i];return NULL;}
unsigned rs_active(const rs_state *s){unsigned i,n=0;for(i=0;i<RS_ENEMIES;i++)n+=s->enemies[i].active!=0;return n;}
rs_handle rs_create(rs_state *s,const rs_spawn *p){
 unsigned i;rs_enemy *e;if(!s||!p||s->error)return 0;
 if(p->linked&&!rs_find(s,p->master)){s->error=RS_BAD_HANDLE;return 0;}
 for(i=0;i<RS_ENEMIES;i++)if(!s->enemies[i].active)break;
 if(i==RS_ENEMIES)return 0;
 if(s->next_id==UINT32_MAX||s->spawned==UINT32_MAX){s->error=RS_OVERFLOW;return 0;}
 e=&s->enemies[i];memset(e,0,sizeof *e);e->id=s->next_id++;e->active=1;e->x=p->x;e->y=p->y;e->vx=p->vx;e->vy=p->vy;
 e->master=p->master;e->linked=p->linked;e->behavior=p->behavior;e->hp=p->hp;e->item=p->item;e->score=p->score;e->mirrored=p->mirrored;s->spawned++;return e->id;
}
int rs_register_boss(rs_state *s,unsigned slot,rs_handle h){
 if(!s||slot>=RS_BOSSES||!rs_find(s,h)||s->bosses[slot])return 0;
 s->bosses[slot]=h;emit(s,RS_TRACE_REGISTER,h,slot,RS_LANES,0);return 1;
}
int rs_unregister_boss(rs_state *s,unsigned slot,rs_handle h){
 if(!s||slot>=RS_BOSSES||!h||s->bosses[slot]!=h)return 0;
 s->bosses[slot]=0;emit(s,RS_TRACE_UNREGISTER,h,slot,RS_LANES,0);return 1;
}
static void remove_one(rs_state *s,rs_enemy *e,rs_removal why){e->active=0;s->removed[why]++;emit(s,RS_TRACE_REMOVE,e->id,(unsigned)why,RS_LANES,e->behavior);}
int rs_remove(rs_state *s,rs_handle h,rs_removal why){
 unsigned i,pass;rs_enemy *e=rs_find(s,h);if(!e||why<RS_DEATH||why>RS_MASTER_REMOVED)return 0;
 /* Reserve enough counter space for worst-case cascade before mutating. */
 if(s->removed[why]>UINT32_MAX-RS_ENEMIES||s->removed[RS_MASTER_REMOVED]>UINT32_MAX-RS_ENEMIES){s->error=RS_OVERFLOW;return 0;}
 remove_one(s,e,why);
 for(pass=0;pass<RS_ENEMIES;pass++){unsigned changed=0;for(i=0;i<RS_ENEMIES;i++){
  e=&s->enemies[i];if(e->active&&e->linked&&!rs_find(s,e->master)){remove_one(s,e,RS_MASTER_REMOVED);changed=1;}
 }if(!changed)break;}return 1;
}
int rs_emit_edge(rs_state *s,unsigned channel){if(!s||channel>=RS_EDGES)return 0;if(s->edge[channel]==UINT32_MAX){s->error=RS_OVERFLOW;return 0;}s->edge[channel]++;emit(s,RS_TRACE_EDGE,0,channel,RS_LANES,0);return 1;}
int rs_set_velocity(rs_state *s,rs_handle h,int32_t x,int32_t y){rs_enemy *e=rs_find(s,h);if(!e)return 0;e->vx=x;e->vy=y;return 1;}
int rs_publish_event(rs_state *s,int32_t value){unsigned i,n=0;if(!s||value<0)return 0;for(i=0;i<RS_EVENT_SLOTS;i++)if(s->event_slots[i]<0){s->event_slots[i]=value;n++;}return (int)n;}
static int boss_active(rs_state *s,unsigned slot){return rs_find(s,s->bosses[slot])!=NULL;}
static void lane_step(rs_state *s,unsigned lane){
 rs_lane *l=&s->lanes[lane];unsigned dispatched=0;if(l->ended)return;l->blocked=0;
 while(l->pc<l->count){const rs_event *e=&l->events[l->pc];rs_handle h;
  if(e->tick>l->tick)break;
  if(e->tick<l->tick){s->error=RS_BAD_PROGRAM;return;}
  if(dispatched++==RS_DISPATCH_BUDGET){s->error=RS_BUDGET;return;}
  if(!(e->difficulty_mask&s->difficulty_bit)&&e->op!=RS_END){l->pc++;continue;}
  switch(e->op){
  case RS_SPAWN:
   if((e->skip_if_boss_present&&s->boss_present)||(e->skip_if_suppressed&&s->suppress_spawns)){
    if(s->skipped==UINT32_MAX){s->error=RS_OVERFLOW;return;}s->skipped++;emit(s,RS_TRACE_SKIP,0,0,lane,e->spawn.behavior);break;
   }
   h=rs_create(s,&e->spawn);if(!h){
    if(s->error)return;
    if(e->drop_if_full){
     if(s->pool_dropped==UINT32_MAX){s->error=RS_OVERFLOW;return;}
     s->pool_dropped++;emit(s,RS_TRACE_POOL_DROP,0,0,lane,e->spawn.behavior);break;
    }
    l->blocked=1;return;
   }
   emit(s,RS_TRACE_SPAWN,h,0,lane,e->spawn.behavior);if(s->on_spawn)s->on_spawn(s,h,s->context);break;
  case RS_WAIT_BOSS_EMPTY:if(boss_active(s,e->argument)){l->blocked=1;return;}break;
  case RS_WAIT_EDGE:if(s->edge[e->argument]<e->value){l->blocked=1;return;}break;
  case RS_EMIT_EDGE:if(!rs_emit_edge(s,e->argument))return;break;
  case RS_WAIT_SIGNAL:if(s->signal!=e->value){l->blocked=1;return;}break;
  case RS_SET_SIGNAL:s->signal=e->value;emit(s,RS_TRACE_SIGNAL,0,0,lane,0);break;
  case RS_WAIT_MESSAGE:if(s->message_busy){l->blocked=1;return;}break;
  case RS_WAIT_EVENT:{unsigned i,n=0;for(i=0;i<RS_EVENT_SLOTS;i++)if(s->event_slots[i]==(int32_t)e->value){s->event_slots[i]=-1;n++;}if(!n){l->blocked=1;return;}break;}
  case RS_PUBLISH_EVENT:(void)rs_publish_event(s,(int32_t)e->value);break;
  case RS_CONTROL:{int result;if(!s->control){s->error=RS_UNIMPLEMENTED;return;}result=s->control(s,e,s->context);if(result<0){s->error=RS_UNIMPLEMENTED;return;}if(!result){l->blocked=1;return;}break;}
  case RS_END:l->ended=1;break;
  }
  l->pc++;if(l->ended||s->error)return;
 }
 if(l->tick==UINT32_MAX){s->error=RS_OVERFLOW;return;}l->tick++;
}
void rs_step(rs_state *s){
 unsigned i;if(!s||s->paused||s->error)return;if(s->wall_tick==UINT32_MAX){s->error=RS_OVERFLOW;return;}
 for(i=0;i<RS_LANES;i++){lane_step(s,i);if(s->error)return;}
 for(i=0;i<RS_ENEMIES;i++){rs_enemy *e=&s->enemies[i];int64_t x,y;if(!e->active)continue;
  x=(int64_t)e->x+e->vx;y=(int64_t)e->y+e->vy;
  if(e->local_tick==UINT32_MAX||x<INT32_MIN||x>INT32_MAX||y<INT32_MIN||y>INT32_MAX){s->error=RS_OVERFLOW;return;}
  e->x=(int32_t)x;e->y=(int32_t)y;e->local_tick++;
 }s->wall_tick++;
}

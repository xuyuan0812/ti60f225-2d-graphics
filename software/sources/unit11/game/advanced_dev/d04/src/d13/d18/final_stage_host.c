#include "final_stage_host.h"
#include <string.h>
#include <limits.h>
typedef struct {int time;unsigned op,mask,offset;float a[7];} r6h_fact;
#include "../d19/fractional_clock.h"
#include "timeline_6a.inc"
#include "timeline_6b.inc"
static int fail(r6h_state*h,int e){h->error=e;return 0;}
int r6h_init(r6h_state*h,r6p_state*s,r6h_message_fn message,void*ctx){if(!h||!s||!message||s->error)return 0;memset(h,0,sizeof*h);h->program=s;h->message=message;h->context=ctx;for(unsigned i=1;i<4;i++)h->ended[i]=1;for(unsigned i=0;i<4;i++)h->events[i]=-1;return 1;}
static int boss(r6p_state*s,int slot){for(unsigned i=0;i<R6P_ACTORS;i++)if(s->actors[i].active&&s->actors[i].boss_slot==slot)return(int)i;return -1;}
static int lane_step(r6h_state*h,unsigned lane){
 r6p_state*s=h->program;const r6h_fact*facts=s->route==R6P_ROUTE_6A?timeline_6a:timeline_6b;unsigned count=s->route==R6P_ROUTE_6A?sizeof timeline_6a/sizeof*timeline_6a:sizeof timeline_6b/sizeof*timeline_6b;
 h->blocked[lane]=0;if(h->ended[lane])return 1;
 for(unsigned guard=0;h->pc[lane]<count;guard++){
  if(guard>512)return fail(h,1);const r6h_fact*f=&facts[h->pc[lane]];if(f->time<0){h->ended[lane]=1;break;}if(h->clock[lane]<(unsigned)f->time)break;
  if(h->clock[lane]>(unsigned)f->time||!(f->mask&2)){h->pc[lane]++;continue;}
  switch(f->op){
  case 0:case 1:case 2:{
   if(s->boss_present||s->suppress_timeline_spawns){h->skipped++;break;}
   unsigned slot;for(slot=0;slot<R6P_ACTORS&&s->actors[slot].active;slot++);if(slot==R6P_ACTORS){h->pool_dropped++;break;}
   rb_vec p={f->a[1],f->a[2]};int hp=(int)f->a[3],item=(int)f->a[4],score=(int)f->a[5];
   if(f->op==2){unsigned hi,lo;if(!s->random_u16(s->context,&hi)||!s->random_u16(s->context,&lo)||hi>65535||lo>65535)return fail(h,2);p.x=(float)((long double)((hi<<16)|lo)/4294967296.0L*(long double)(f->a[2]-f->a[1])+(long double)f->a[1]);p.y=f->a[3];hp=(int)f->a[4];item=(int)f->a[5];score=(int)f->a[6];}
   if(!r6p_spawn_mirrored(s,(unsigned)f->a[0],p,hp,item,score,f->op==1,&slot))return fail(h,3);h->spawned++;break;}
  case 6:if(h->message(h->context,0,(int)f->a[0])!=1)return fail(h,4);break;
  case 7:{int r=h->message(h->context,1,0);if(r<0)return fail(h,4);if(r){h->blocked[lane]=1;return 1;}break;}
  case 8:{int index=boss(s,(int)f->a[0]);if(index<0||!r6p_pending_slot(s,(unsigned)index,(unsigned)f->a[1]))return fail(h,5);break;}
  case 10:if(boss(s,(int)f->a[0])>=0){h->blocked[lane]=1;return 1;}break;
  case 13:{unsigned matched=0;for(unsigned j=0;j<4;j++)if(h->events[j]==(int)f->a[0]){h->events[j]=-1;matched++;}if(!matched){h->blocked[lane]=1;return 1;}break;}
  case 14:for(unsigned j=0;j<4;j++)if(h->events[j]<0)h->events[j]=(int)f->a[0];break;
  default:return fail(h,6);
  }
  h->pc[lane]++;
 }
 if(h->clock[lane]>INT_MAX)return fail(h,7);int time=(int)h->clock[lane];if(!rfc_tick_parts(&time,&h->clock_fraction[lane],s->frame_scale))return fail(h,7);h->clock[lane]=(unsigned)time;return 1;
}
int r6h_timelines(r6h_state*h){if(!h||h->error||!h->program||h->program->error)return 0;for(unsigned i=0;i<4;i++)if(!lane_step(h,i))return 0;if(h->wall_tick==UINT_MAX)return fail(h,7);h->wall_tick++;return 1;}
int r6h_step(r6h_state*h,r6p_damage_fn damage,void*ctx){if(!damage||!r6h_timelines(h))return 0;for(unsigned i=0;i<R6P_ACTORS;i++)if(!r6p_tick_slot(h->program,i,damage,ctx))return fail(h,3);return 1;}

int r6h_end_stage(r6h_state*h){return h&&!h->error&&r6_finish_end_stage(&h->finish);}
int r6h_transition(r6h_state*h,int retries,int replay,int practice){return h&&!h->error&&r6_finish_tick(&h->finish,h->program->route,retries,replay,practice);}
int r6h_finished(const r6h_state*h){return h&&!h->error&&!h->program->error&&h->finish.transition_state==3&&h->finish.game_cleared&&h->finish.next_supervisor==9;}

#include "stage3_host.h"
#include <string.h>
#include <limits.h>
typedef struct {int time;unsigned op,mask,offset;float a[7];} r3h_fact;
#include "timeline_facts.inc"
static int fail(r3h_state*h,int e){h->error=e;return 0;}
int r3h_init(r3h_state*h,r3p_state*s,r3h_message_fn message,void*ctx){if(!h||!s||!message||s->error)return 0;memset(h,0,sizeof*h);h->program=s;h->message=message;h->context=ctx;for(unsigned i=0;i<4;i++)h->events[i]=-1;return 1;}
static int boss(r3p_state*s,int slot){for(unsigned i=0;i<R3P_ACTORS;i++)if(s->actors[i].active&&s->actors[i].boss_slot==slot)return(int)i;return -1;}
static int lane_step(r3h_state*h,unsigned lane){
 r3p_state*s=h->program;const r3h_fact*all[]={lane0,lane1,lane2,lane3};const unsigned counts[]={sizeof lane0/sizeof*lane0,sizeof lane1/sizeof*lane1,sizeof lane2/sizeof*lane2,sizeof lane3/sizeof*lane3};const r3h_fact*facts=all[lane];unsigned count=counts[lane];
 h->blocked[lane]=0;if(h->ended[lane])return 1;
 for(unsigned guard=0;h->pc[lane]<count;guard++){
  if(guard>512)return fail(h,1);const r3h_fact*f=&facts[h->pc[lane]];if(f->time<0){h->ended[lane]=1;break;}if(h->clock[lane]<(unsigned)f->time)break;
  if(h->clock[lane]>(unsigned)f->time||!(f->mask&2)){h->pc[lane]++;continue;}
  switch(f->op){
  case 0:case 1:case 2:{
   if(s->boss_present||s->suppress_timeline_spawns){h->skipped++;break;}
   unsigned slot;for(slot=0;slot<R3P_ACTORS&&s->actors[slot].active;slot++);if(slot==R3P_ACTORS){h->pool_dropped++;break;}
   rb_vec p={f->a[1],f->a[2]};int hp=(int)f->a[3],item=(int)f->a[4],score=(int)f->a[5];
   if(f->op==2){unsigned hi,lo;if(!s->random_u16(s->context,&hi)||!s->random_u16(s->context,&lo)||hi>65535||lo>65535)return fail(h,2);p.x=(float)((long double)((hi<<16)|lo)/4294967296.0L*(long double)(f->a[2]-f->a[1])+(long double)f->a[1]);p.y=f->a[3];hp=(int)f->a[4];item=(int)f->a[5];score=(int)f->a[6];}
   if(!r3p_spawn_mirrored(s,(unsigned)f->a[0],p,hp,item,score,f->op==1,&slot))return fail(h,3);h->spawned++;break;}
  case 6:if(h->message(h->context,0,(int)f->a[0])!=1)return fail(h,4);break;
  case 7:{int r=h->message(h->context,1,0);if(r<0)return fail(h,4);if(r){h->blocked[lane]=1;return 1;}break;}
  case 8:{int index=boss(s,(int)f->a[0]);if(index<0||!r3p_pending_slot(s,(unsigned)index,(unsigned)f->a[1]))return fail(h,5);break;}
  case 10:if(boss(s,(int)f->a[0])>=0){h->blocked[lane]=1;return 1;}break;
  case 13:{unsigned matched=0;for(unsigned j=0;j<4;j++)if(h->events[j]==(int)f->a[0]){h->events[j]=-1;matched++;}if(!matched){h->blocked[lane]=1;return 1;}break;}
  case 14:for(unsigned j=0;j<4;j++)if(h->events[j]<0)h->events[j]=(int)f->a[0];break;
  default:return fail(h,6);
  }
  h->pc[lane]++;
 }
 if(h->clock[lane]==UINT_MAX)return fail(h,7);h->clock[lane]++;return 1;
}
int r3h_timelines(r3h_state*h){if(!h||h->error||!h->program||h->program->error)return 0;for(unsigned lane=0;lane<4;lane++)if(!lane_step(h,lane))return 0;if(h->wall_tick==UINT_MAX)return fail(h,7);h->wall_tick++;return 1;}
int r3h_step(r3h_state*h,r3p_damage_fn damage,void*ctx){if(!damage||!r3h_timelines(h))return 0;for(unsigned i=0;i<R3P_ACTORS;i++)if(!r3p_tick_slot(h->program,i,damage,ctx))return fail(h,3);return 1;}

#include "extra_timeline.h"
#include <string.h>
#include <limits.h>
typedef struct {int time;unsigned op,mask,offset;float a[7];} rxh_fact;
#include "../d19/fractional_clock.h"
#include "timeline_extra.inc"
static int fail(rxh_state*h,int e){h->error=e;return 0;}
int rxh_init(rxh_state*h,rxp_state*s,rxh_message_fn message,void*ctx){if(!h||!s||!message||s->error)return 0;memset(h,0,sizeof*h);h->program=s;h->message=message;h->context=ctx;for(unsigned i=2;i<4;i++)h->ended[i]=1;for(unsigned i=0;i<4;i++)h->events[i]=-1;return 1;}
static int boss(rxp_state*s,int slot){for(unsigned i=0;i<RXP_ACTORS;i++)if(s->actors[i].active&&s->actors[i].boss_slot==slot)return(int)i;return -1;}
static int lane_step(rxh_state*h,unsigned lane){
 if(lane>=2)return h->ended[lane]?1:fail(h,8);
 rxp_state*s=h->program;const rxh_fact*facts=timeline_extra[lane];unsigned count=timeline_extra_count[lane];
 h->blocked[lane]=0;if(h->ended[lane])return 1;
 for(unsigned guard=0;h->pc[lane]<count;guard++){
  if(guard>512)return fail(h,1);const rxh_fact*f=&facts[h->pc[lane]];if(f->time<0){h->ended[lane]=1;break;}if(h->clock[lane]<(unsigned)f->time)break;
  if(h->clock[lane]>(unsigned)f->time||!(f->mask&15)){h->pc[lane]++;continue;}
  switch(f->op){
  case 0:case 1:case 2:{
   if(s->boss_present||s->suppress_timeline_spawns){h->skipped++;break;}
   unsigned slot;for(slot=0;slot<RXP_ACTORS&&s->actors[slot].active;slot++);if(slot==RXP_ACTORS){h->pool_dropped++;break;}
   rb_vec p={f->a[1],f->a[2]};int hp=(int)f->a[3],item=(int)f->a[4],score=(int)f->a[5];
   if(f->op==2){unsigned hi,lo;if(!s->random_u16(s->context,&hi)||!s->random_u16(s->context,&lo)||hi>65535||lo>65535)return fail(h,2);p.x=(float)((long double)((hi<<16)|lo)/4294967296.0L*(long double)(f->a[2]-f->a[1])+(long double)f->a[1]);p.y=f->a[3];hp=(int)f->a[4];item=(int)f->a[5];score=(int)f->a[6];}
   if(!rxp_spawn_mirrored(s,(unsigned)f->a[0],p,hp,item,score,f->op==1,&slot))return fail(h,3);h->spawned++;break;}
  case 6:if(h->message(h->context,0,(int)f->a[0])!=1)return fail(h,4);break;
  case 7:{int r=h->message(h->context,1,0);if(r<0)return fail(h,4);if(r){h->blocked[lane]=1;return 1;}break;}
  case 8:{int index=boss(s,(int)f->a[0]);if(index<0||!rxp_pending_slot(s,(unsigned)index,(unsigned)f->a[1]))return fail(h,5);break;}
  case 10:if(boss(s,(int)f->a[0])>=0){h->blocked[lane]=1;return 1;}break;
  case 13:{unsigned matched=0;for(unsigned j=0;j<4;j++)if(h->events[j]==(int)f->a[0]){h->events[j]=-1;matched++;}if(!matched){h->blocked[lane]=1;return 1;}break;}
  case 14:for(unsigned j=0;j<4;j++)if(h->events[j]<0)h->events[j]=(int)f->a[0];break;
  default:return fail(h,6);
  }
  h->pc[lane]++;
 }
 if(h->clock[lane]>INT_MAX)return fail(h,7);int time=(int)h->clock[lane];if(!rfc_tick_parts(&time,&h->clock_fraction[lane],s->frame_scale))return fail(h,7);h->clock[lane]=(unsigned)time;return 1;
}
int rxh_timelines(rxh_state*h){if(!h||h->error||!h->program||h->program->error)return 0;for(unsigned i=0;i<4;i++)if(!lane_step(h,i))return 0;if(h->wall_tick==UINT_MAX)return fail(h,7);h->wall_tick++;return 1;}
int rxh_step(rxh_state*h,rxp_damage_fn damage,void*ctx){if(!damage||!rxh_timelines(h))return 0;for(unsigned i=0;i<RXP_ACTORS;i++)if(!rxp_tick_slot(h->program,i,damage,ctx))return fail(h,3);return 1;}

int rxh_all_lanes_ended(const rxh_state*h){return h&&!h->error&&h->ended[0]&&h->ended[1];}

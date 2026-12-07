#include "lastword_timeline.h"
#include <string.h>
#include <limits.h>
static float number(const rwh_fact*f,unsigned k){float v;if(f->types[k]=='f')memcpy(&v,&f->raw[k],4);else v=(float)(int32_t)f->raw[k];return v;}
static int fail(rwh_state*h,int e){h->error=e;return 0;}
int rwh_init(rwh_state*h,rwp_state*s){if(!h||!s||s->error||!s->challenge)return 0;memset(h,0,sizeof*h);h->program=s;for(unsigned i=0;i<4;i++)h->ended[i]=!s->challenge->data->timeline_count[i];return 1;}
static int boss(rwp_state*s,int slot){for(unsigned i=0;i<RWP_ACTORS;i++)if(s->actors[i].active&&s->actors[i].boss_linked&&s->actors[i].boss_slot==slot)return(int)i;return -1;}
static int lane_step(rwh_state*h,unsigned lane){
 rwp_state*s=h->program;const rwh_fact*facts=s->challenge->data->timeline[lane];unsigned count=s->challenge->data->timeline_count[lane];
 h->blocked[lane]=0;if(h->ended[lane]||h->retry_requested)return 1;
 for(unsigned guard=0;h->pc[lane]<count;guard++){
  if(guard>512)return fail(h,1);const rwh_fact*f=&facts[h->pc[lane]];if(f->time<0){h->ended[lane]=1;break;}if(h->clock[lane]<(unsigned)f->time)break;
  if(h->clock[lane]>(unsigned)f->time||!(f->mask&2)){h->pc[lane]++;continue;}
  switch(f->op){
  case 0:case 1:{
   if(s->boss_present||s->suppress_timeline_spawns){h->skipped++;break;}
   unsigned slot;for(slot=0;slot<RWP_ACTORS&&s->actors[slot].active;slot++);if(slot==RWP_ACTORS){h->pool_dropped++;break;}
   rb_vec p={number(f,1),number(f,2)};if(!rwp_spawn_mirrored(s,f->raw[0],p,(int32_t)f->raw[3],(int32_t)f->raw[4],(int32_t)f->raw[5],f->op==1,&slot))return fail(h,3);h->spawned++;break;}
  case 10:if(boss(s,(int32_t)f->raw[0])>=0){h->blocked[lane]=1;return 1;}break;
  case 16:h->retry_requested=s->retry_requested=1;break;
  default:return fail(h,6);
  }
  h->pc[lane]++;
 }
 if(h->clock[lane]>INT_MAX)return fail(h,7);int time=(int)h->clock[lane];if(!rwc_tick_parts(&time,&h->clock_fraction[lane],s->frame_scale))return fail(h,7);h->clock[lane]=(unsigned)time;return 1;
}
int rwh_timelines(rwh_state*h){if(!h||h->error||!h->program||h->program->error)return 0;for(unsigned i=0;i<4;i++)if(!lane_step(h,i))return 0;if(h->wall_tick==UINT_MAX)return fail(h,7);h->wall_tick++;return 1;}
int rwh_step(rwh_state*h,rwp_damage_fn damage,void*ctx){if(!damage||!rwh_timelines(h))return 0;for(unsigned i=0;i<RWP_ACTORS;i++)if(!rwp_tick_slot(h->program,i,damage,ctx))return fail(h,3);return 1;}
int rwh_all_lanes_ended(const rwh_state*h){return h&&!h->error&&h->ended[0]&&h->ended[1]&&h->ended[2]&&h->ended[3];}

#include "boss.h"
#include <limits.h>
#include <string.h>
static unsigned needs(int s) {
 switch(s) {
 case 16: case 26: case 33: case 38: case 44: case 48:
 return RBC_NEEDS_FIRE|RBC_NEEDS_MOTION|RBC_NEEDS_EFFECTS|RBC_NEEDS_FAMILIARS;
 default:return RBC_NEEDS_MOTION|RBC_NEEDS_EFFECTS;
 }
}
static int emit(rbc_state *b,rbc_event_kind k,int from) {
 rbc_event e; memset(&e,0,sizeof e); e.kind=k;e.entity=b->entity;e.age=b->age;
 e.sub=b->sub;e.from_sub=from;e.hp=b->hp;e.death_target=b->death_target;
 e.timer_target=b->timer_target;e.timer_limit=b->timer_limit;e.spell_id=b->spell_id;
 e.needs=(k==RBC_ENTER||k==RBC_PROGRAM_TICK)?needs(b->sub):RBC_NEEDS_NONE;
 if(k==RBC_END_SPELL||k==RBC_DEATH||k==RBC_TIMEOUT||k==RBC_LIFE_TRANSITION)
 e.needs|=RBC_NEEDS_REWARDS|RBC_NEEDS_EFFECTS;
 if(!b->host(b->context,&e)){b->error=RBC_HOST_FAILED;return 0;} return 1;
}
static void timer(rbc_state *b,int limit,int sub){b->timer_limit=limit;b->timer_target=sub;b->boss_timer=0;}
static int end_spell(rbc_state *b){if(!emit(b,RBC_END_SPELL,b->sub))return 0;b->spell_id=-1;return 1;}
static int enter(rbc_state *b,int s){
 int old=b->sub;b->sub=s;b->age=0;b->entry_tick=1;
 switch(s){
 case 15:b->hp=6000;b->damageable=0;b->damage_reduction=60;timer(b,1260,18);break;
 case 16:b->death_mode=1;b->damageable=1;b->death_target=18;break; /* preserve midboss clock */
 case 18:b->damageable=0;if(!end_spell(b))return 0;break;
 case 25:b->hp=60000;b->damageable=0;b->damage_reduction=60;timer(b,180000,38);break;
 case 26:case 33:
  if(!end_spell(b))return 0;
  b->hp=13000;b->damageable=1;b->damage_reduction=s==26?120:150;
  b->death_mode=s==26?2:3;b->death_target=s==26?33:50;b->life_threshold=s==26?1500:1800;
  b->life_target=s==26?38:44;timer(b,s==26?1800:1920,b->life_target);break;
 case 37:b->hp=1600;b->damageable=0;break;
 case 38:case 44:case 48:
  b->damageable=0;timer(b,s==38?1920:s==44?2220:2400,s==44?33:s==38?33:51);
  /* opcode153 COPIES current death ownership, not its apparent literal. */
  b->timer_target=b->death_target;b->spell_id=s==38?3:s==44?7:10;
  b->capture_valid=1;b->timed_out=0;
  if(!emit(b,RBC_START_SPELL,old))return 0;break;
 case 50:case 51:
  b->death_mode=0;b->damageable=0;b->death_target=-1;b->hp=1;b->exit_loops=6;b->exit_clock=0;
  break;
 default:b->error=RBC_UNSUPPORTED;return 0;
 }
 return emit(b,RBC_ENTER,old);
}
int rbc_init(rbc_state *b,int mode,rbc_host_fn host,void *context){
 if(!b||!host||mode!=0)return 0;
 memset(b,0,sizeof *b);b->mode_normal=1;b->host=host;b->context=context;
 b->sub=b->pending_sub=b->death_target=b->timer_target=b->timer_limit=-1;
 b->life_threshold=b->life_target=b->spell_id=-1;return 1;
}
int rbc_spawn(rbc_state *b,uint32_t id,int sub,int threshold){
 if(!b||!id||b->active||b->slot_owner||b->error||!b->mode_normal)return 0;
 if(sub!=15&&sub!=25&&sub!=37){b->error=RBC_UNSUPPORTED;return 0;}
 if(sub==37&&threshold!=0&&threshold!=2){b->error=RBC_BAD_INPUT;return 0;}
 if(sub==37)b->lastspell_decided=1;
 if(sub==15||sub==25){b->completed_endboss=0;b->lastspell_decided=0;}
 if(sub==37&&threshold==0)return 1; /* TERMINATE before SET_BOSS */
 b->entity=id;b->active=1;b->slot_owner=id;b->pending_sub=-1;
 b->death_target=b->timer_target=b->timer_limit=b->life_threshold=b->life_target=-1;
 b->boss_timer=0;b->spell_id=-1;b->capture_valid=b->timed_out=0;
 if(!enter(b,sub))return 0;return emit(b,RBC_REGISTER,-1);
}
int rbc_pending_slot(rbc_state *b,uint32_t id,unsigned slot){
 if(!b||b->error||!b->active||id!=b->entity||b->sub!=25||slot!=1)return 0;
 b->pending_sub=26;return 1;
}
int rbc_release_expected(rbc_state *b,uint32_t id){
 if(!b||!id||b->slot_owner!=id||b->entity!=id)return 0;
 b->slot_owner=0;return emit(b,RBC_UNREGISTER,b->sub);
}
int rbc_waiting(const rbc_state *b){return b&&b->active&&b->slot_owner==b->entity&&b->slot_owner!=0;}
void rbc_invalidate_capture(rbc_state *b){if(b)b->capture_valid=0;}
static int program(rbc_state *b){
 if(!emit(b,RBC_PROGRAM_TICK,b->sub))return 0;
 if(b->sub==15&&b->age==60)return enter(b,16)&&emit(b,RBC_PROGRAM_TICK,15);
 if(b->sub==37&&b->age==132){b->death_mode=3;b->death_target=51;return enter(b,48)&&emit(b,RBC_PROGRAM_TICK,37);}
 if((b->sub==38||b->sub==44||b->sub==48)&&b->age==90){
 b->damageable=1;b->damage_reduction=b->sub==48?120:180;
 if(b->sub==38){b->death_mode=2;b->death_target=33;}
 }
 if(b->sub==18&&b->age==90){if(!rbc_release_expected(b,b->entity))return 0;b->active=0;}
 if(b->sub==50){
 /* Six t1..t10 passes; JUMP_DEC changes local clock to0, not wall age.
    Subsequent same-update redispatch sees next instruction t1>0. */
 if(!b->entry_tick)++b->exit_clock;
 if(b->exit_clock==10){b->exit_clock=0;if(--b->exit_loops==0){
 if(!end_spell(b)||!rbc_release_expected(b,b->entity))return 0;
 b->completed_endboss=1;b->active=0; /* control object detached; host retains nonboss visual actor */
 }}
 }
 if(b->sub==51){ /* Both var10099 branches reach unregister in same ECL run;
 all six visual loops have tick0, finite and no yield. Host renders if needed. */
 if(!end_spell(b)||!rbc_release_expected(b,b->entity))return 0;b->active=0;
 }
 return 1;
}
static int tick_impl(rbc_state *b,int damage,int pause,rbc_damage_fn hit,void *hit_context){
 int target,from,guard=0;
 if(!b||damage<0||(pause!=0&&pause!=1)||b->error)return 0;
 if(!b->active||pause)return 1;
 if(b->pending_sub>=0){target=b->pending_sub;b->pending_sub=-1;if(!enter(b,target))return 0;}
 rerun:
 if(++guard>4){b->error=RBC_UNSUPPORTED;return 0;}
 if(!program(b)||!b->active)return b->error==RBC_OK;
 if(b->life_threshold>=0&&b->hp<b->life_threshold){
 target=b->life_target;b->hp=b->life_threshold;b->life_threshold=-1;b->timer_limit=-1;
 from=b->sub;if(!emit(b,RBC_LIFE_TRANSITION,from)||!enter(b,target))return 0;goto rerun;
 }
 if(b->timer_limit>=0&&b->boss_timer>=(uint32_t)b->timer_limit){
 target=b->timer_target;if(target<0){b->error=RBC_UNSUPPORTED;return 0;}
 if(b->life_threshold>0){b->hp=b->life_threshold;b->life_threshold=-1;}
 b->timer_limit=-1;b->boss_timer=0;b->capture_valid=0;b->timed_out=1;
 from=b->sub;if(!emit(b,RBC_TIMEOUT,from)||!enter(b,target))return 0;goto rerun;
 }
 if(hit){damage=hit(hit_context,b);if(damage<0){b->error=RBC_HOST_FAILED;return 0;}}
 if(b->damageable){b->hp=damage>=b->hp?0:b->hp-damage;
 if(b->hp<=0&&b->death_target>=0){
 target=b->death_target;b->death_target=-1;b->timer_limit=-1;b->life_threshold=-1;
 b->damageable=0;b->hp=b->death_mode==3?1:0;b->pending_sub=target;
 if(!emit(b,RBC_DEATH,b->sub))return 0;
 }}
 if(b->age==UINT32_MAX||b->boss_timer==UINT32_MAX){b->error=RBC_BAD_INPUT;return 0;}
 ++b->age;++b->boss_timer;b->entry_tick=0;
 if(b->damage_reduction>0)--b->damage_reduction;
 return 1;
}
int rbc_tick(rbc_state *b,int damage,int pause){return tick_impl(b,damage,pause,0,0);}
int rbc_tick_with_damage(rbc_state *b,rbc_damage_fn hit,void *context,int pause){
 if(!hit)return 0;return tick_impl(b,0,pause,hit,context);
}
int rbc_message1(rbc_exit *e,const rbc_state *b){
 if(!e||!b||b->error||rbc_waiting(b)||!b->completed_endboss||!b->lastspell_decided||(b->sub!=50&&b->sub!=51))return 0;
 memset(e,0,sizeof *e);e->message1_started=1;return 1;
}
int rbc_show_results(rbc_exit *e,int start,int target){
 if(!e||!e->message1_started||e->results_started||start<=0||target<start||target>INT_MAX-4)return 0;
 e->results_started=1;e->display_current=start;e->display_target=target;return 1;
}
int rbc_result_update(rbc_exit *e,int fast){
 if(!e||(fast!=0&&fast!=1))return 0;if(!e->results_started)return 1;
 /* Source checks target BEFORE timer/display increment. */
 if(e->display_current&&e->display_current>=e->display_target&&!e->transition_state)e->transition_state=2;
 if(e->display_timer>=60){
 e->display_current+=fast?4:1;if(e->display_current>e->display_target)e->display_current=e->display_target;
 }else ++e->display_timer;
 return 1;
}
int rbc_consume_transition(rbc_exit *e,int replay,int practice,int clock_time){
 if(!e||e->transition_state!=2||replay||practice||clock_time<0||clock_time>=12)return 0;
 e->next_stage=2;e->transition_state=1;return 1;
}

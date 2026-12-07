#include "reward_clock.h"
#include "../d26/shared_time.h"
#include <string.h>
#include <limits.h>
#include <math.h>
void ri_spell_clock_init(RiSpellClock*c){memset(c,0,sizeof*c);}
int ri_spell_clock_start(RiSpellClock*c,RiState*s,int limit,float x,float y){
 if(!c||!s||limit<=0||!isfinite(x)||!isfinite(y))return 0;
 ri_flush_reward_on_spell_start(s);
 c->capture_valid=1;c->timeout_spell=0;c->active=1;c->time_limit=c->time_remaining=limit;c->remaining_fraction=0;c->effect_fraction=0;
 c->effect_x=x;c->effect_y=y;c->effect_timer=0;c->effect_alive=1;return 1;
}
int ri_spell_clock_end(RiSpellClock*c,RiState*s,int valid,int transition,int timeout){
 if(!c||!s)return 0;
 s->spell_bonus_disabled=0;if(!c->active)return 1;
 c->active=0;
 if(!transition&&valid){
  ++s->run_captures;s->spell_bonus_award=s->spell_bonus_progress;if(c->effect_alive)s->spell_bonus_pending=1;
  if(!ri_capture_reward(s,c->time_limit,c->time_remaining,timeout,c->effect_x,c->effect_y))return 0;
  c->effect_timer=0;c->effect_fraction=0;
  /* Source capture requires its fixed-slot spell effect to still exist. */
  if(!c->effect_alive){s->completeness&=~RI_C_SPELL;return 0;}
 }else c->effect_alive=0;
 return 1;
}
void ri_spell_clock_update(RiSpellClock*c,RiState*s,const RiPlayer*p,float x,float y,int tracking_disabled,int deathfreeze,int scriptfreeze){ri_spell_clock_update_dt(c,s,p,x,y,tracking_disabled,deathfreeze,scriptfreeze,1);}
void ri_spell_clock_update_dt(RiSpellClock*c,RiState*s,const RiPlayer*p,float x,float y,int tracking_disabled,int deathfreeze,int scriptfreeze,float dt){
 if(!c||!s||!p||deathfreeze||scriptfreeze)return;
 if(!rst_rate_valid(dt)){s->error=1;return;}
 if(c->active){if(c->capture_valid&&!c->timeout_spell&&!s->spell_bonus_disabled){unsigned amount=(unsigned)((double)(s->spell_bonus_counter/60u)*(double)dt);s->spell_bonus_progress-=amount;s->spell_bonus_progress-=s->spell_bonus_progress%10u;}if(!tracking_disabled){c->effect_x+=(x-c->effect_x)/16;c->effect_y+=(y-c->effect_y)/16;}}
 else if(s->reward_active&&c->effect_alive){ri_reward_tick_fraction(s,c->effect_timer,c->effect_fraction,p);c->effect_x=s->reward_x;c->effect_y=s->reward_y;if(!s->reward_active)c->effect_alive=0;}
 if(c->time_remaining>INT_MIN&&!rst_decrement(&c->time_remaining,&c->remaining_fraction,dt))s->error=1;
}
void ri_spell_effect_update(RiSpellClock*c,int frozen,int animation_alive){ri_spell_effect_update_dt(c,frozen,animation_alive,1);}
void ri_spell_effect_update_dt(RiSpellClock*c,int frozen,int animation_alive,float dt){
 if(!c||!c->effect_alive||!rst_rate_valid(dt))return;
 if(!frozen){if(!animation_alive)c->effect_alive=0;else if(c->effect_timer<UINT_MAX)(void)rst_tick_unsigned(&c->effect_timer,&c->effect_fraction,dt);}
}

int ri_spell_clock_start_bonus(RiSpellClock*c,RiState*s,int limit,float x,float y,unsigned bonus,int timeout){if(limit<60)return 0;if(!ri_spell_clock_start(c,s,limit,x,y))return 0;s->spell_bonus_progress=bonus;s->spell_bonus_limit=timeout?99999990u:bonus;s->spell_bonus_counter=(bonus-bonus/7u)/(unsigned)(limit/60);s->spell_bonus_disabled=0;c->timeout_spell=timeout!=0;return 1;}

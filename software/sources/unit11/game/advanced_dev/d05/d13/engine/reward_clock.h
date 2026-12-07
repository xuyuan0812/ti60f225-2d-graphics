#ifndef RI_REWARD_CLOCK_H
#define RI_REWARD_CLOCK_H
#include "items.h"
/* Spellcard clocks are independent of mutable Enemy callback timer fields. */
typedef struct {
 int active,time_limit,time_remaining,effect_alive,capture_valid,timeout_spell;
 unsigned effect_timer;
 float remaining_fraction,effect_fraction;
 float effect_x,effect_y;
} RiSpellClock;
void ri_spell_clock_init(RiSpellClock*);
int ri_spell_clock_start(RiSpellClock*,RiState*,int enemy_timer_limit,
                         float enemy_local_x,float enemy_local_y);
/* Call exactly where source EndSpell runs in the enemy scan. */
int ri_spell_clock_end(RiSpellClock*,RiState*,int capture_valid,
                       int timer_callback_transition,int timeout_spell);
/* Priority12: source Spellcard::OnUpdate. Both flags suppress this function. */
void ri_spell_clock_update(RiSpellClock*,RiState*,const RiPlayer*,
 float enemy_world_x,float enemy_world_y,int tracking_disabled,
 int deathbomb_freeze,int scripted_freeze);
/* Priority13: source EffectManager increments the surviving effect timer.
   animation_alive is a source-lifetime proof supplied by the host, not a TTL. */
void ri_spell_effect_update(RiSpellClock*,int deathbomb_freeze,int animation_alive);
void ri_spell_clock_update_dt(RiSpellClock*,RiState*,const RiPlayer*,float,float,int,int,int,float);
void ri_spell_effect_update_dt(RiSpellClock*,int,int,float);
int ri_spell_clock_start_bonus(RiSpellClock*,RiState*,int,float,float,unsigned,int);
#endif

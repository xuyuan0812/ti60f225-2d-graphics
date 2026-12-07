#ifndef REFERENCE_BOSS_CONTROL_H
#define REFERENCE_BOSS_CONTROL_H
#include <stdint.h>
/* Control projection only. No heap, original assets, bytecode or VM. */
typedef enum { RBC_OK, RBC_BAD_INPUT, RBC_UNSUPPORTED, RBC_HOST_FAILED, RBC_STALE } rbc_error;
typedef enum { RBC_ENTER, RBC_PROGRAM_TICK, RBC_LIFE_TRANSITION, RBC_TIMEOUT,
 RBC_DEATH, RBC_REGISTER, RBC_UNREGISTER, RBC_END_SPELL, RBC_START_SPELL } rbc_event_kind;
typedef enum { RBC_NEEDS_NONE=0, RBC_NEEDS_FIRE=1, RBC_NEEDS_MOTION=2,
 RBC_NEEDS_EFFECTS=4, RBC_NEEDS_FAMILIARS=8, RBC_NEEDS_REWARDS=16 } rbc_needs;
typedef struct { rbc_event_kind kind; uint32_t entity,age; int sub,from_sub;
 int hp,death_target,timer_target,timer_limit,spell_id; unsigned needs;
 /* age is elapsed control age, NOT the looping ECL instruction clock. */
} rbc_event;
/* Must implement requested program and external side effects; 0 fails closed.
 A mock returning 1 is allowed ONLY in explicitly labelled control tests. */
typedef int (*rbc_host_fn)(void *, const rbc_event *);
typedef struct { uint32_t entity,slot_owner,age,boss_timer; int sub,pending_sub;
 int hp,death_target,timer_target,timer_limit,life_threshold,life_target;
 int death_mode,damageable,damage_reduction,spell_id,capture_valid,timed_out;
 int active,entry_tick,exit_loops,exit_clock,mode_normal;
 int completed_endboss,lastspell_decided; rbc_error error;
 rbc_host_fn host; void *context;
} rbc_state;
/* mode must be 0 (Normal story); replay, stage/spell practice rejected. */
int rbc_init(rbc_state *,int mode,rbc_host_fn,void *);
/* Spawn sub15/25/37 only. Sub37 requires exact threshold-state 0 or 2 from
 booked+pending+field time orbs >= Last Spell threshold (not booked alone).
 Executes entry control synchronously so scheduler WAIT sees slot immediately. */
int rbc_spawn(rbc_state *,uint32_t entity,int sub,int threshold_state);
/* Pending slot1 of Sub25 maps to26; no guessed numeric direct-sub dispatch. */
int rbc_pending_slot(rbc_state *,uint32_t entity,unsigned slot);
/* damage must ALREADY be host collision/cap/spell/reduction processed. Tick
 runs script, prior-life callback, timeout, current damage/death, timer advance.
 pause=1 freezes this control update; host must resolve source pause conditions. */
int rbc_tick(rbc_state *,int processed_damage,int pause);
/* Production integration: query damage AFTER callback transitions and rerun,
 so spell/reduction state is current. Return negative to fail closed. */
typedef int (*rbc_damage_fn)(void *,const rbc_state *);
int rbc_tick_with_damage(rbc_state *,rbc_damage_fn,void *,int pause);
int rbc_waiting(const rbc_state *);
int rbc_release_expected(rbc_state *,uint32_t entity);
void rbc_invalidate_capture(rbc_state *);
/* Stage1 result transition contract. Message VM/clock-increment calculation are
 host-owned. No END_STAGE-op11 shortcut and no hardcoded clear-walltime. */
typedef struct { int message1_started,results_started,display_timer;
 int display_current,display_target,transition_state,next_stage; } rbc_exit;
int rbc_message1(rbc_exit *,const rbc_state *);
int rbc_show_results(rbc_exit *,int clock_start,int clock_target);
int rbc_result_update(rbc_exit *,int shoot_or_skip);
int rbc_consume_transition(rbc_exit *,int replay,int practice,int clock_time);
#endif

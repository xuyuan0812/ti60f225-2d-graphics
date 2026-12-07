#ifndef REFERENCE_LASTWORD_PROGRAM_H
#define REFERENCE_LASTWORD_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#include <stddef.h>
#include "lastword_clock.h"
#include "lastword_laser.h"
#include "lastword_transforms.h"
typedef struct {unsigned sub,offset;int time;unsigned op,mask,argc,target,form;uint32_t raw[14];char types[15];} rwp_fact;
typedef struct {unsigned first,end;} rwp_sub_range;
typedef struct {int time;unsigned op,mask,offset,argc;uint32_t raw[7];char types[8];} rwh_fact;
typedef struct {const rwp_fact*facts;const rwp_sub_range*ranges;unsigned sub_count;const rwh_fact*timeline[4];unsigned timeline_count[4];} rwp_data;
typedef struct {int current_spell,display_number,current_stage,difficulty,practice_mode,spell_practice,initial_power;unsigned pattern_sub;int initial_hp;const char*name,*ecl,*enemy_anm;const rwp_data*data;} rwp_challenge_info;
typedef enum {RWP_OUTCOME_PENDING,RWP_OUTCOME_CAPTURED,RWP_OUTCOME_FAILED} rwp_outcome;
const rwp_challenge_info*rwp_challenge(int current_spell);
#define RWP_ACTORS 480
#define RWP_STACK 16
#define RWP_CONTEXTS 5
typedef enum { RWP_PRESENTATION, RWP_FAMILIAR_SPAWN, RWP_FAMILIAR_REMOVE, RWP_CONTROL, RWP_SHOT, RWP_FAMILIAR_READY,RWP_HOST_EFFECT,RWP_LASER } rwp_event_kind;
typedef enum { RWP_REMOVE_SCRIPT, RWP_REMOVE_DEATH, RWP_REMOVE_LIFE, RWP_REMOVE_TIMEOUT, RWP_REMOVE_KILL_ALL, RWP_REMOVE_HOST } rwp_remove_reason;
typedef struct { rwp_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; int32_t integer_args[14]; uint32_t raw_args[14];char operand_types[15]; unsigned argc; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; rwp_remove_reason reason; } rwp_event;
typedef int (*rwp_event_fn)(void *,const rwp_event *);
typedef int (*rwp_random_angle_fn)(void *,float *);
typedef int (*rwp_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*rwp_random_unit_fn)(void *,float *);
typedef int (*rwp_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4],fraction; } rwp_interpolation;
typedef struct { unsigned pc,sub; int time,secondary;float time_fraction,secondary_fraction;int repeating_ex;unsigned repeating_token; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];rwp_interpolation interpolation[8]; } rwp_context;
typedef struct { unsigned active,depth;rwp_context now,stack[RWP_STACK]; } rwp_thread;
typedef struct {
 unsigned active,sub,age,id,generation,active_context; float motion_fraction,boss_fraction,shoot_fraction,damage_fraction; int pending_slot,timeout_spell,no_damage_during_stop; rm_motion motion;
 float main_anm_rotation;int trail_flags,trail_history,trail_collision,trail_stride;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox,secondary_hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];rwp_thread threads[RWP_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,boss_linked,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; rwp_remove_reason pending_reason;
} rwp_actor;
typedef enum { RWP_OK,RWP_BAD_INPUT,RWP_HOST_FAILED,RWP_RNG_MISSING,RWP_MOTION_FAILED,RWP_UNSUPPORTED,RWP_CAPACITY } rwp_error;
typedef struct {
 const rwp_challenge_info*challenge;const rwp_fact*facts;const rwp_sub_range*sub_ranges;
 int current_spell,current_stage,difficulty,practice_mode,spell_practice,death_dissolve_mode,scripted_freeze;
 int night_blindness_alpha,screen_effect_counter,time_scale_flags;float night_blindness_radius;
 int failure_pending,retry_requested,bonus_updates_disabled,spell_score_limit; rwp_outcome outcome; unsigned spell_starts,spell_ends,spawn_from_bullet_dropped;
 rwbt_pool*bullets;rl_probe_fn special_laser_probe;void*special_laser_context;
 unsigned sub_count;unsigned visited_subs[156];float frame_scale;int spell_timer_frames,player_shots_suppressed; rwl_clock laser_clock;rl_pool lasers; unsigned lasers_created,laser_full_returns; rwp_actor actors[RWP_ACTORS];int captured_spellcards; int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;rwp_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 int (*lastspell_query)(void *,int *);void *lastspell_context;
 int (*pre_callbacks)(void*,const rwp_actor*);void*pre_callbacks_context;
 rwp_event_fn event;rwp_random_angle_fn random_angle;rwp_random_bounded_fn random_bounded;rwp_random_unit_fn random_unit;rwp_random_u16_fn random_u16;void *context;
} rwp_state;
typedef int (*rwp_damage_fn)(void *,const rwp_actor *);
int rwp_init(rwp_state *,int current_spell,int rank,rwp_event_fn,rwp_random_angle_fn,rwp_random_bounded_fn,rwp_random_unit_fn,rwp_random_u16_fn,void *);
#ifdef LWPACK_OWNED_BOARD3
/* Borrows a completely validated owned view for the whole VM/timeline lifetime.
   Restricted metadata/IDs match the existing3 selector; no unported card entry. */
int rwp_init_prepared(rwp_state*,const rwp_challenge_info*,int rank,rwp_event_fn,rwp_random_angle_fn,rwp_random_bounded_fn,rwp_random_unit_fn,rwp_random_u16_fn,void*);
#endif
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int rwp_spawn(rwp_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int rwp_spawn_mirrored(rwp_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int rwp_tick_slot(rwp_state *,unsigned slot,rwp_damage_fn,void *);
int rwp_remove(rwp_state *,unsigned slot,rwp_remove_reason);
int rwp_pending_slot(rwp_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
/* Enemy half of source KillAllNonBossEnemies; host separately owns rewards. */
int rwp_kill_nonboss(rwp_state*);
int rwp_marked_bullet(rwp_state*,unsigned parent,rb_vec position);
int rwp_complete_stage_ready(void);
/* Host performs player2-frame trigger and40-frame effect, then invokes finish. */
int rwp_begin_failure(rwp_state*);
int rwp_finish_failure(rwp_state*);
int rwp_manual_bomb_allowed(const rwp_state*);
int rwp_bind_bullets(rwp_state*,rwbt_pool*);
int rwp_bullet_collision_allowed(const rwp_state*,unsigned);
size_t rwp_memory_bytes(void);
size_t rwp_fact_bytes(void);
#endif

#ifndef REFERENCE_FINAL_STAGE_PROGRAM_H
#define REFERENCE_FINAL_STAGE_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#include "../d19/fractional_clock.h"
#include "final_laser.h"
typedef enum {R6P_ROUTE_6A=6,R6P_ROUTE_6B=7} r6p_route;
#define R6P_ACTORS 480
#define R6P_STACK 16
#define R6P_CONTEXTS 5
typedef enum { R6P_PRESENTATION, R6P_FAMILIAR_SPAWN, R6P_FAMILIAR_REMOVE, R6P_CONTROL, R6P_SHOT, R6P_FAMILIAR_READY,R6P_HOST_EFFECT,R6P_LASER } r6p_event_kind;
typedef enum { R6P_REMOVE_SCRIPT, R6P_REMOVE_DEATH, R6P_REMOVE_LIFE, R6P_REMOVE_TIMEOUT, R6P_REMOVE_KILL_ALL, R6P_REMOVE_HOST } r6p_remove_reason;
typedef struct { r6p_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; unsigned argc; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; r6p_remove_reason reason; } r6p_event;
typedef int (*r6p_event_fn)(void *,const r6p_event *);
typedef int (*r6p_random_angle_fn)(void *,float *);
typedef int (*r6p_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*r6p_random_unit_fn)(void *,float *);
typedef int (*r6p_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4],fraction; } r6p_interpolation;
typedef struct { unsigned pc,sub; int time,secondary;float time_fraction,secondary_fraction;int repeating_ex;unsigned repeating_token; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];r6p_interpolation interpolation[8]; } r6p_context;
typedef struct { unsigned active,depth;r6p_context now,stack[R6P_STACK]; } r6p_thread;
typedef struct {
 unsigned active,sub,age,id,generation,active_context; float motion_fraction,boss_fraction,shoot_fraction,damage_fraction; int pending_slot,timeout_spell,no_damage_during_stop; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];r6p_thread threads[R6P_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; r6p_remove_reason pending_reason;
} r6p_actor;
typedef enum { R6P_OK,R6P_BAD_INPUT,R6P_HOST_FAILED,R6P_RNG_MISSING,R6P_MOTION_FAILED,R6P_UNSUPPORTED,R6P_CAPACITY } r6p_error;
typedef struct {
 r6p_route route;unsigned sub_count;unsigned visited_subs[128];float frame_scale;int spell_timer_frames,player_shots_suppressed; r6l_clock laser_clock;rl_pool lasers; unsigned lasers_created,laser_full_returns; r6p_actor actors[R6P_ACTORS];int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;r6p_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 int (*lastspell_query)(void *,int *);void *lastspell_context;
 int (*pre_callbacks)(void*,const r6p_actor*);void*pre_callbacks_context;
 r6p_event_fn event;r6p_random_angle_fn random_angle;r6p_random_bounded_fn random_bounded;r6p_random_unit_fn random_unit;r6p_random_u16_fn random_u16;void *context;
} r6p_state;
typedef int (*r6p_damage_fn)(void *,const r6p_actor *);
int r6p_init(r6p_state *,r6p_route route,int difficulty,int rank,r6p_event_fn,r6p_random_angle_fn,r6p_random_bounded_fn,r6p_random_unit_fn,r6p_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int r6p_spawn(r6p_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int r6p_spawn_mirrored(r6p_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int r6p_tick_slot(r6p_state *,unsigned slot,r6p_damage_fn,void *);
int r6p_remove(r6p_state *,unsigned slot,r6p_remove_reason);
int r6p_pending_slot(r6p_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
/* Enemy half of source KillAllNonBossEnemies; host separately owns rewards. */
int r6p_kill_nonboss(r6p_state*);
int r6p_marked_bullet(r6p_state*,unsigned parent,rb_vec position);
int r6p_complete_stage_ready(void);
#endif

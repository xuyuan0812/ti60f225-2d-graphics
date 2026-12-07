#ifndef REFERENCE_STAGE3_PROGRAM_H
#define REFERENCE_STAGE3_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#define R3P_ACTORS 480
#define R3P_STACK 16
#define R3P_CONTEXTS 5
typedef enum { R3P_PRESENTATION, R3P_FAMILIAR_SPAWN, R3P_FAMILIAR_REMOVE, R3P_CONTROL, R3P_SHOT, R3P_FAMILIAR_READY,R3P_HOST_EFFECT,R3P_LASER } r3p_event_kind;
typedef enum { R3P_REMOVE_SCRIPT, R3P_REMOVE_DEATH, R3P_REMOVE_LIFE, R3P_REMOVE_TIMEOUT, R3P_REMOVE_KILL_ALL, R3P_REMOVE_HOST } r3p_remove_reason;
typedef struct { r3p_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; unsigned argc; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; r3p_remove_reason reason; } r3p_event;
typedef int (*r3p_event_fn)(void *,const r3p_event *);
typedef int (*r3p_random_angle_fn)(void *,float *);
typedef int (*r3p_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*r3p_random_unit_fn)(void *,float *);
typedef int (*r3p_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4]; } r3p_interpolation;
typedef struct { unsigned pc,sub; int time,secondary; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];r3p_interpolation interpolation[8]; } r3p_context;
typedef struct { unsigned active,depth;r3p_context now,stack[R3P_STACK]; } r3p_thread;
typedef struct {
 unsigned active,sub,age,id,generation; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];r3p_thread threads[R3P_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; r3p_remove_reason pending_reason;
} r3p_actor;
typedef enum { R3P_OK,R3P_BAD_INPUT,R3P_HOST_FAILED,R3P_RNG_MISSING,R3P_MOTION_FAILED,R3P_UNSUPPORTED,R3P_CAPACITY } r3p_error;
typedef struct {
 rl_pool lasers; unsigned lasers_created,laser_full_returns; r3p_actor actors[R3P_ACTORS];int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;r3p_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 int (*lastspell_query)(void *,int *);void *lastspell_context;
 int (*pre_callbacks)(void*,const r3p_actor*);void*pre_callbacks_context;
 r3p_event_fn event;r3p_random_angle_fn random_angle;r3p_random_bounded_fn random_bounded;r3p_random_unit_fn random_unit;r3p_random_u16_fn random_u16;void *context;
} r3p_state;
typedef int (*r3p_damage_fn)(void *,const r3p_actor *);
int r3p_init(r3p_state *,int difficulty,int rank,r3p_event_fn,r3p_random_angle_fn,r3p_random_bounded_fn,r3p_random_unit_fn,r3p_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int r3p_spawn(r3p_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int r3p_spawn_mirrored(r3p_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int r3p_tick_slot(r3p_state *,unsigned slot,r3p_damage_fn,void *);
int r3p_remove(r3p_state *,unsigned slot,r3p_remove_reason);
int r3p_pending_slot(r3p_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
/* Enemy half of source KillAllNonBossEnemies; host separately owns rewards. */
int r3p_kill_nonboss(r3p_state*);
int r3p_complete_stage_ready(void);
#endif

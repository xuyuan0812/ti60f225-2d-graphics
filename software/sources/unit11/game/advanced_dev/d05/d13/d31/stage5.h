#ifndef REFERENCE_STAGE5_PROGRAM_H
#define REFERENCE_STAGE5_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#define R5P_ACTORS 480
#define R5P_STACK 16
#define R5P_CONTEXTS 5
typedef enum { R5P_PRESENTATION, R5P_FAMILIAR_SPAWN, R5P_FAMILIAR_REMOVE, R5P_CONTROL, R5P_SHOT, R5P_FAMILIAR_READY,R5P_HOST_EFFECT,R5P_LASER,R5P_LASER_PROBE } r5p_event_kind;
typedef enum { R5P_REMOVE_SCRIPT, R5P_REMOVE_DEATH, R5P_REMOVE_LIFE, R5P_REMOVE_TIMEOUT, R5P_REMOVE_KILL_ALL, R5P_REMOVE_HOST } r5p_remove_reason;
typedef struct { int index,counter; int pulse_frames,pulse_intensity; uint32_t pulse_color; int shake_mode,shake_a,shake_b,shake_frames; int fixed_slots[2],spell_vm_count; } r5p_ex_effect;
typedef struct { r5p_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; unsigned argc; r5p_ex_effect effect; rl_rect probe; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; r5p_remove_reason reason; } r5p_event;
typedef int (*r5p_event_fn)(void *,const r5p_event *);
typedef int (*r5p_random_angle_fn)(void *,float *);
typedef int (*r5p_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*r5p_random_unit_fn)(void *,float *);
typedef int (*r5p_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4]; } r5p_interpolation;
typedef struct { unsigned pc,sub; int time,secondary; unsigned repeating_token; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];r5p_interpolation interpolation[8]; } r5p_context;
typedef struct { unsigned active,depth;r5p_context now,stack[R5P_STACK]; } r5p_thread;
typedef struct {
 unsigned active,sub,age,id,generation; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];r5p_thread threads[R5P_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 float anm_rotation; rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; r5p_remove_reason pending_reason;
} r5p_actor;
typedef enum { R5P_OK,R5P_BAD_INPUT,R5P_HOST_FAILED,R5P_RNG_MISSING,R5P_MOTION_FAILED,R5P_UNSUPPORTED,R5P_CAPACITY } r5p_error;
typedef struct {
 rl_pool lasers; unsigned lasers_created; int scripted_update_freeze,screen_effect_counter; r5p_actor actors[R5P_ACTORS];int (*lastspell_query)(void *,int *);void *lastspell_context;int (*pre_callbacks)(void*,const r5p_actor*);void *pre_callbacks_context;int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;r5p_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 r5p_event_fn event;r5p_random_angle_fn random_angle;r5p_random_bounded_fn random_bounded;r5p_random_unit_fn random_unit;r5p_random_u16_fn random_u16;void *context;
} r5p_state;
typedef int (*r5p_damage_fn)(void *,const r5p_actor *);
int r5p_init(r5p_state *,int difficulty,int rank,r5p_event_fn,r5p_random_angle_fn,r5p_random_bounded_fn,r5p_random_unit_fn,r5p_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int r5p_spawn(r5p_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int r5p_spawn_mirrored(r5p_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int r5p_tick_slot(r5p_state *,unsigned slot,r5p_damage_fn,void *);
int r5p_remove(r5p_state *,unsigned slot,r5p_remove_reason);
int r5p_pending_slot(r5p_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
int r5p_kill_nonboss(r5p_state *);
int r5p_complete_stage_ready(void);
#endif

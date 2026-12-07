#ifndef REFERENCE_STAGE4B_PROGRAM_H
#define REFERENCE_STAGE4B_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#define R4B_ACTORS 480
#define R4B_STACK 16
#define R4B_CONTEXTS 5
typedef enum { R4B_PRESENTATION, R4B_FAMILIAR_SPAWN, R4B_FAMILIAR_REMOVE, R4B_CONTROL, R4B_SHOT, R4B_FAMILIAR_READY,R4B_HOST_EFFECT,R4B_LASER,R4B_LASER_PROBE } r4b_event_kind;
typedef enum { R4B_REMOVE_SCRIPT, R4B_REMOVE_DEATH, R4B_REMOVE_LIFE, R4B_REMOVE_TIMEOUT, R4B_REMOVE_KILL_ALL, R4B_REMOVE_HOST } r4b_remove_reason;
typedef struct { int index,counter; int pulse_frames,pulse_intensity; uint32_t pulse_color; int shake_mode,shake_a,shake_b,shake_frames; int fixed_slots[2],spell_vm_count; } r4b_ex_effect;
typedef struct { r4b_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; unsigned argc; r4b_ex_effect effect; rl_rect probe; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; r4b_remove_reason reason; } r4b_event;
typedef int (*r4b_event_fn)(void *,const r4b_event *);
typedef int (*r4b_random_angle_fn)(void *,float *);
typedef int (*r4b_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*r4b_random_unit_fn)(void *,float *);
typedef int (*r4b_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4]; } r4b_interpolation;
typedef struct { unsigned pc,sub; int time,secondary; unsigned repeating_token; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];r4b_interpolation interpolation[8]; } r4b_context;
typedef struct { unsigned active,depth;r4b_context now,stack[R4B_STACK]; } r4b_thread;
typedef struct {
 unsigned active,sub,age,id,generation; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];r4b_thread threads[R4B_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 float anm_rotation; rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; r4b_remove_reason pending_reason;
} r4b_actor;
typedef enum { R4B_OK,R4B_BAD_INPUT,R4B_HOST_FAILED,R4B_RNG_MISSING,R4B_MOTION_FAILED,R4B_UNSUPPORTED,R4B_CAPACITY } r4b_error;
typedef struct {
 rl_pool lasers; unsigned lasers_created; int scripted_update_freeze,screen_effect_counter; r4b_actor actors[R4B_ACTORS];int (*lastspell_query)(void *,int *);void *lastspell_context;int (*pre_callbacks)(void*,const r4b_actor*);void *pre_callbacks_context;int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;r4b_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 r4b_event_fn event;r4b_random_angle_fn random_angle;r4b_random_bounded_fn random_bounded;r4b_random_unit_fn random_unit;r4b_random_u16_fn random_u16;void *context;
} r4b_state;
typedef int (*r4b_damage_fn)(void *,const r4b_actor *);
int r4b_init(r4b_state *,int difficulty,int rank,r4b_event_fn,r4b_random_angle_fn,r4b_random_bounded_fn,r4b_random_unit_fn,r4b_random_u16_fn,void *);
/* Native-owned storage: inactive unused call-stack payload is unspecified; both
 * spawn paths still fully clear each actor before activation. Generic init above
 * retains its complete zero-initialization contract. */
int r4b_init_native(r4b_state *,int difficulty,int rank,r4b_event_fn,r4b_random_angle_fn,r4b_random_bounded_fn,r4b_random_unit_fn,r4b_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int r4b_spawn(r4b_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int r4b_spawn_mirrored(r4b_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int r4b_tick_slot(r4b_state *,unsigned slot,r4b_damage_fn,void *);
int r4b_remove(r4b_state *,unsigned slot,r4b_remove_reason);
int r4b_pending_slot(r4b_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
int r4b_kill_nonboss(r4b_state *);
int r4b_complete_stage_ready(void);
#endif

#ifndef REFERENCE_STAGE2_PROGRAM_H
#define REFERENCE_STAGE2_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#define RSP_ACTORS 480
#define RSP_STACK 16
#define RSP_CONTEXTS 5
typedef enum { RSP_PRESENTATION, RSP_FAMILIAR_SPAWN, RSP_FAMILIAR_REMOVE, RSP_CONTROL, RSP_SHOT, RSP_FAMILIAR_READY,RSP_HOST_EFFECT } rsp_event_kind;
typedef enum { RSP_REMOVE_SCRIPT, RSP_REMOVE_DEATH, RSP_REMOVE_LIFE, RSP_REMOVE_TIMEOUT, RSP_REMOVE_KILL_ALL, RSP_REMOVE_HOST } rsp_remove_reason;
typedef struct { rsp_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[9]; unsigned argc; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; rsp_remove_reason reason; } rsp_event;
typedef int (*rsp_event_fn)(void *,const rsp_event *);
typedef int (*rsp_random_angle_fn)(void *,float *);
typedef int (*rsp_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*rsp_random_unit_fn)(void *,float *);
typedef int (*rsp_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4]; } rsp_interpolation;
typedef struct { unsigned pc,sub; int time,secondary; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];rsp_interpolation interpolation[8]; } rsp_context;
typedef struct { unsigned active,depth;rsp_context now,stack[RSP_STACK]; } rsp_thread;
typedef struct {
 unsigned active,sub,age,id,generation; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];rsp_thread threads[RSP_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 unsigned linked_child_count; int pending_remove; rsp_remove_reason pending_reason;
} rsp_actor;
typedef enum { RSP_OK,RSP_BAD_INPUT,RSP_HOST_FAILED,RSP_RNG_MISSING,RSP_MOTION_FAILED,RSP_UNSUPPORTED,RSP_CAPACITY } rsp_error;
typedef struct {
 /* Before life/time callbacks, after source script and movement.
    -1 failure, 0 cull, 1 retain. NULL preserves component-only behavior. */
 int (*pre_callbacks)(void *,const rsp_actor *);void *pre_callbacks_context;
 /* Query operand10098 at actual execution, after earlier same-frame rewards. */
 int (*lastspell_query)(void *,int *);void *lastspell_context;
 rsp_actor actors[RSP_ACTORS];int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;rsp_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 rsp_event_fn event;rsp_random_angle_fn random_angle;rsp_random_bounded_fn random_bounded;rsp_random_unit_fn random_unit;rsp_random_u16_fn random_u16;void *context;
} rsp_state;
typedef int (*rsp_damage_fn)(void *,const rsp_actor *);
int rsp_init(rsp_state *,int difficulty,int rank,rsp_event_fn,rsp_random_angle_fn,rsp_random_bounded_fn,rsp_random_unit_fn,rsp_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int rsp_spawn(rsp_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int rsp_spawn_mirrored(rsp_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int rsp_tick_slot(rsp_state *,unsigned slot,rsp_damage_fn,void *);
int rsp_remove(rsp_state *,unsigned slot,rsp_remove_reason);
/* Source GUI and phase clear: set death callback now; run it at its next slot. */
int rsp_kill_nonboss(rsp_state *);
int rsp_pending_slot(rsp_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
int rsp_complete_stage_ready(void);
#endif

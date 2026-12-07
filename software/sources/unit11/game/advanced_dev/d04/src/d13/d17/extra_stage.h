#ifndef REFERENCE_EXTRA_STAGE_PROGRAM_H
#define REFERENCE_EXTRA_STAGE_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#include "../d20/laser.h"
#include "../d19/fractional_clock.h"
#include "extra_laser.h"
typedef enum {RXP_ROUTE_EXTRA=8} rxp_route;
#define RXP_ACTORS 480
#define RXP_STACK 16
#define RXP_CONTEXTS 5
typedef enum { RXP_PRESENTATION, RXP_FAMILIAR_SPAWN, RXP_FAMILIAR_REMOVE, RXP_CONTROL, RXP_SHOT, RXP_FAMILIAR_READY,RXP_HOST_EFFECT,RXP_LASER } rxp_event_kind;
typedef enum { RXP_REMOVE_SCRIPT, RXP_REMOVE_DEATH, RXP_REMOVE_LIFE, RXP_REMOVE_TIMEOUT, RXP_REMOVE_KILL_ALL, RXP_REMOVE_HOST } rxp_remove_reason;
typedef struct { rxp_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[14]; int32_t integer_args[14]; unsigned argc; rl_desc laser; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score,point_drop_count,power_drop_count; rxp_remove_reason reason; } rxp_event;
typedef int (*rxp_event_fn)(void *,const rxp_event *);
typedef int (*rxp_random_angle_fn)(void *,float *);
typedef int (*rxp_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*rxp_random_unit_fn)(void *,float *);
typedef int (*rxp_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4],fraction; } rxp_interpolation;
typedef struct { unsigned pc,sub; int time,secondary;float time_fraction,secondary_fraction;int repeating_ex;unsigned repeating_token; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];rxp_interpolation interpolation[8]; } rxp_context;
typedef struct { unsigned active,depth;rxp_context now,stack[RXP_STACK]; } rxp_thread;
typedef struct {
 unsigned active,sub,age,id,generation,active_context; float motion_fraction,boss_fraction,shoot_fraction,damage_fraction; int pending_slot,timeout_spell,no_damage_during_stop; rm_motion motion;
 int hp,item_drop,score,point_drop_count,power_drop_count,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox,secondary_hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];rxp_thread threads[RXP_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 rbc_state control;int boss_slot,death_latch,pause_timer,force_pause;int life_threshold[4],life_target[4],subroutine[8];unsigned parent,parent_generation;rb_shooter shooter;
 rl_slots laser_slots; int phase_starting_life; unsigned linked_child_count; int pending_remove; rxp_remove_reason pending_reason;
} rxp_actor;
typedef enum { RXP_OK,RXP_BAD_INPUT,RXP_HOST_FAILED,RXP_RNG_MISSING,RXP_MOTION_FAILED,RXP_UNSUPPORTED,RXP_CAPACITY } rxp_error;
typedef struct {
 rxp_route route;unsigned sub_count;unsigned visited_subs[156];float frame_scale;int spell_timer_frames,player_shots_suppressed; rxl_clock laser_clock;rl_pool lasers; unsigned lasers_created,laser_full_returns; rxp_actor actors[RXP_ACTORS];int captured_spellcards; int rank,player_youkaimode,source_spell_id,suppress_timeline_spawns,lastspell_gate,capture_state,bomb_active,player_state,boss_present;rb_vec player;rxp_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4];
 int (*lastspell_query)(void *,int *);void *lastspell_context;
 int (*pre_callbacks)(void*,const rxp_actor*);void*pre_callbacks_context;
 rxp_event_fn event;rxp_random_angle_fn random_angle;rxp_random_bounded_fn random_bounded;rxp_random_unit_fn random_unit;rxp_random_u16_fn random_u16;void *context;
} rxp_state;
typedef int (*rxp_damage_fn)(void *,const rxp_actor *);
int rxp_init(rxp_state *,rxp_route route,int difficulty,int rank,rxp_event_fn,rxp_random_angle_fn,rxp_random_bounded_fn,rxp_random_unit_fn,rxp_random_u16_fn,void *);
/* Return slot through out_slot; synchronous age zero ECL runs before returning. */
int rxp_spawn(rxp_state *,unsigned sub,rb_vec position,int hp,int item,int score,unsigned *out_slot);
/* Invoke once per actual ascending enemy slot after all timelines. New actors
   in later slots run age one this frame; earlier slots wait for next frame. */
int rxp_spawn_mirrored(rxp_state *,unsigned sub,rb_vec position,int hp,int item,int score,int mirrored,unsigned *out_slot);
int rxp_tick_slot(rxp_state *,unsigned slot,rxp_damage_fn,void *);
int rxp_remove(rxp_state *,unsigned slot,rxp_remove_reason);
int rxp_pending_slot(rxp_state *,unsigned actor,unsigned slot);
/* Only semantic VM availability. Production readiness additionally requires
   timeline/message/ex-opcode host effects and original behavior validation. */
/* Enemy half of source KillAllNonBossEnemies; host separately owns rewards. */
int rxp_kill_nonboss(rxp_state*);
int rxp_marked_bullet(rxp_state*,unsigned parent,rb_vec position);
int rxp_complete_stage_ready(void);
#endif

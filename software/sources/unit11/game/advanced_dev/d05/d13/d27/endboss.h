#ifndef REFERENCE_ENDBOSS_PROGRAM_H
#define REFERENCE_ENDBOSS_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#define REP_FAMILIARS 64
#define REP_STACK 4
#define REP_CONTEXTS 2 /* only child slot zero occurs in the reached Normal graph */
typedef enum { REP_PRESENTATION, REP_FAMILIAR_SPAWN, REP_FAMILIAR_REMOVE, REP_CONTROL, REP_SHOT, REP_FAMILIAR_READY } rep_event_kind;
typedef enum { REP_REMOVE_SCRIPT, REP_REMOVE_DEATH, REP_REMOVE_LIFE, REP_REMOVE_TIMEOUT, REP_REMOVE_KILL_ALL, REP_REMOVE_HOST } rep_remove_reason;
typedef struct { rep_event_kind kind; unsigned source_offset,actor,generation,sub,age,opcode; int local_clock; float args[9]; unsigned argc; rbc_event control; rb_descriptor shot; rbt_program transforms; rb_vec origin; int hp,item_drop,score; rep_remove_reason reason; } rep_event;
typedef int (*rep_event_fn)(void *,const rep_event *);
typedef int (*rep_random_angle_fn)(void *,float *);
typedef int (*rep_random_bounded_fn)(void *,unsigned,unsigned *);
typedef int (*rep_random_unit_fn)(void *,float *);
typedef int (*rep_random_u16_fn)(void *,unsigned *);
typedef struct { int active,variable,timer,duration,curve,easing;float p[4]; } rep_interpolation;
typedef struct { unsigned pc,sub; int time,secondary; int iv[8],extra_i[4],call_i[4]; float fv[8],extra_f[2],call_f[4];rep_interpolation interpolation[8]; } rep_context;
typedef struct { unsigned active,depth;rep_context now,stack[REP_STACK]; } rep_thread;
typedef struct {
 unsigned active,sub,age,id,generation; rm_motion motion;
 int hp,item_drop,score,damage_reduction,accepts_damage,damageable,collision,no_sprite,allow_offscreen,no_death,form_effect,youkai_aligned,suppress_death_effects;
 rb_vec hitbox; float minimum_player_distance_squared; int inherited_offset,linked,clamp;float bounds[4];
 int iv[8];float fv[8];rep_thread threads[REP_CONTEXTS];
 rbt_program transforms;rb_vec shoot_offset;int spawn_sound;rb_rank_influence rank_influence;
 unsigned linked_child_count; int pending_remove; rep_remove_reason pending_reason;
} rep_actor;
typedef rep_actor rep_familiar;
typedef enum { REP_OK,REP_BAD_INPUT,REP_HOST_FAILED,REP_RNG_MISSING,REP_MOTION_FAILED,REP_UNSUPPORTED,REP_CAPACITY } rep_error;
typedef struct {
 rbc_state boss;rm_motion motion;rep_actor main;rep_familiar familiars[REP_FAMILIARS];
 int rank,player_youkaimode,source_spell_id,lastspell_threshold_state,spell_capture_state,pause_timer,stage_time_stop;rb_vec player;rep_error error;
 unsigned error_offset,error_opcode,shots,spawned,removed,generation;
 int shared_i[4];float shared_f[4]; rbc_event pending_start,pending_end;int has_start,has_end;
 rep_event_fn event;rep_random_angle_fn random_angle;rep_random_bounded_fn random_bounded;rep_random_unit_fn random_unit;rep_random_u16_fn random_u16;void *context;
} rep_state;
int rep_init(rep_state *,int difficulty,int rank,rep_event_fn,rep_random_angle_fn,rep_random_bounded_fn,rep_random_unit_fn,rep_random_u16_fn,void *);
int rep_spawn(rep_state *,uint32_t entity);
int rep_spawn_lastspell(rep_state *,uint32_t entity,int threshold_state);
int rep_boss_host(void *,const rbc_event *);
/* Host calls each actor exactly in its actual enemy-slot scan order. Birth runs
   synchronous age zero without position integration; later slot runs age one. */
int rep_tick_familiar(rep_state *,unsigned index);
int rep_finish_familiar(rep_state *,unsigned index);
int rep_remove_familiar(rep_state *,unsigned index);
int rep_remove_familiar_reason(rep_state *,unsigned index,rep_remove_reason);
/* Optional nonboss continuation. Normal sub50 writes LIFE=0 at unregister;
   host must run generic mode0 death in that same slot. This helper refuses
   to run a zero-life actor to the normally unreachable local3010 sentinel. */
int rep_tick_visual(rep_state *);
int rep_tick(rep_state *,rbc_damage_fn,void *,int pause);
#endif

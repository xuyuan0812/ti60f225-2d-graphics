#ifndef REFERENCE_MIDBOSS_PROGRAM_H
#define REFERENCE_MIDBOSS_PROGRAM_H
#include "../d06/boss.h"
#include "../d16/motion.h"
#include "../d11/bullet_transforms.h"
#define RMP_FAMILIARS 8
/* These callbacks are mandatory: unavailable source behavior is an error, not
   a successful no-op. Effects are descriptors, not invented ANM durations. */
typedef enum { RMP_PRESENTATION, RMP_FAMILIAR_SPAWN, RMP_FAMILIAR_REMOVE,
 RMP_CONTROL, RMP_SHOT } rmp_event_kind;
typedef struct {
 rmp_event_kind kind; unsigned source_offset,actor,sub,age,opcode;
 float args[6]; rbc_event control; rb_descriptor shot; rbt_program transforms;
 rb_vec origin;
} rmp_event;
typedef int (*rmp_event_fn)(void *,const rmp_event *);
typedef int (*rmp_random_angle_fn)(void *,float *); /* source RNG angle [-pi,pi) */
typedef int (*rmp_random_bounded_fn)(void *,unsigned bound,unsigned *);
typedef struct { unsigned active,sub,age,id; rm_motion motion; int interval,timer; } rmp_familiar;
typedef enum {RMP_OK,RMP_BAD_INPUT,RMP_HOST_FAILED,RMP_RNG_MISSING,RMP_MOTION_FAILED,RMP_UNSUPPORTED} rmp_error;
typedef struct {
 rm_motion motion; rmp_familiar familiars[RMP_FAMILIARS];
 rbc_state boss; unsigned child17,child17_age,shots,spawned,removed;
 int rank; rb_vec player; rmp_error error; rmp_event_fn event;
 rmp_random_angle_fn random_angle; rmp_random_bounded_fn random_bounded; void *context;
} rmp_state;
int rmp_init(rmp_state *,int difficulty,int rank,rmp_event_fn,
 rmp_random_angle_fn,rmp_random_bounded_fn,void *);
int rmp_spawn(rmp_state *,uint32_t entity);
int rmp_tick(rmp_state *,rbc_damage_fn,void *damage_context,int pause);
/* Exposed for host integration; do not also call rmp_tick on the same frame. */
int rmp_boss_host(void *,const rbc_event *);
/* Per-actor call follows real ascending enemy slot scan, including birth only
   when allocated slot lies after current scan cursor. */
int rmp_tick_familiar(rmp_state *,unsigned index);
/* Isolated later-slot convenience; not a replacement for engine slot order. */
int rmp_tick_familiars(rmp_state *);
int rmp_remove_familiar(rmp_state *,unsigned index);
#endif

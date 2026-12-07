#ifndef REFERENCE_ROAD_H
#define REFERENCE_ROAD_H
#include "../d16/motion.h"
#include <stdint.h>
#define RR_CAPACITY 480
#define RR_PROFILES 16
/* Independent data-driven motion/lifecycle core, not a full ECL interpreter. */
typedef enum { RR_HOLD, RR_APPROACH, RR_CROSS, RR_ORBIT, RR_UNSUPPORTED_KIND } rr_kind;
typedef enum { RR_OK, RR_BAD_INPUT, RR_POOL_FULL, RR_MISSING_RNG, RR_MISSING_AIM, RR_UNSUPPORTED, RR_ARITHMETIC } rr_error;
typedef enum { RR_DEATH, RR_RETREAT, RR_SCRIPT_END, RR_PARENT_DEATH, RR_PARENT_RETREAT } rr_reason;
typedef struct {
 rr_kind kind; uint32_t entry_duration, retreat_tick, terminate_tick, child_tick;
 float entry_angle,entry_speed,retreat_angle,retreat_speed,approach_fraction,feedback;
 float acceleration, random_angle_scale, orbit_angular_speed, orbit_radial_speed;
 uint32_t feedback_ticks,orbit_expand_ticks; uint16_t child_profile,child_hp;
 uint8_t children; float child_angles[4];
} rr_profile;
typedef struct {
 uint32_t id,parent,age; uint16_t profile,hp; uint8_t active,pending,allow_offscreen,seen;
 rr_reason pending_reason; rm_motion motion; rm_vec spawn_position; float inherited_angle;
} rr_actor;
struct rr_world;
/* RNG must return a finite signed unit variate [-1,1]; host owns algorithm and seed.
   Bounds callback: 1 inside, 0 outside, -1 evidence unavailable. It must account
   for actual sprite and trail geometry; never infer from hitbox or screen canvas. */
typedef int (*rr_rng_fn)(void *,float *);
/* Required host adapter; outputs the angle toward player from actor world.
   Source Player::AngleToPoint returns PI/2 for coincident positions.
   Exact VectorAngle/x87 equivalence remains a host-adapter responsibility. */
typedef int (*rr_aim_fn)(void *,rm_vec actor,rm_vec player,float *angle);
typedef int (*rr_bounds_fn)(void *,const rr_actor *);
typedef void (*rr_event_fn)(void *,const rr_actor *,int event,int reason);
typedef struct rr_world {
 rr_actor actors[RR_CAPACITY]; const rr_profile *profiles; unsigned profile_count;
 rm_vec player; uint32_t next_id,tick,rng_calls,removed[5],spawned,pool_dropped;
 int rank,subrank; rr_error error; uint32_t diagnostics;
 rr_rng_fn rng; rr_aim_fn aim; rr_bounds_fn bounds; rr_event_fn event; void *context;
} rr_world;
enum { RR_DIAG_NO_PROJECTILES=1, RR_DIAG_NO_BOUNDS=2, RR_DIAG_NO_DAMAGE=4, RR_DIAG_RANK_HOST_OWNED=8 };
enum { RR_EVENT_SPAWN, RR_EVENT_REMOVE, RR_EVENT_RETREAT, RR_EVENT_CHILDREN };
/* Explicit managed owner; mark raw slot activation, re-enable after raw reset.
 * Generic worlds retain complete ascending scans and arbitrary caller data. */
void rr_index_enable(rr_world *);
void rr_index_forget(rr_world *);
void rr_index_mark(rr_world *,unsigned);
unsigned rr_index_next(const rr_world *,unsigned);
int rr_init(rr_world *,const rr_profile *,unsigned,int rank);
rr_actor *rr_find(rr_world *,uint32_t);
uint32_t rr_spawn(rr_world *,unsigned profile,rm_vec position,unsigned mirror,unsigned hp);
int rr_remove(rr_world *,uint32_t,rr_reason);
void rr_step(rr_world *); /* caller dispatches timelines before this; ascending slots */
int rr_set_rank(rr_world *,int rank,int subrank); /* explicit external rank consumers */
int rr_rank_interval(const rr_world *,int base);
#endif

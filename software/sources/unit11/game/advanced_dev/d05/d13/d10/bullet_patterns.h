#ifndef REFERENCE_BULLET_PATTERNS_H
#define REFERENCE_BULLET_PATTERNS_H
#include <stdint.h>
#define RB_CAPACITY 1536
/* Source aimMode numbering. Resolved operands only; never pass ECL sentinels. */
typedef enum { RB_FAN_AIMED, RB_FAN, RB_CIRCLE_AIMED, RB_CIRCLE,
 RB_OFFSET_AIMED, RB_OFFSET, RB_RANDOM_ANGLE, RB_RANDOM_SPEED, RB_RANDOM } rb_mode;
typedef enum { RB_OK, RB_BAD_INPUT, RB_UNSUPPORTED, RB_NEEDS_HOST, RB_POOL_CLIPPED } rb_status;
typedef struct { float x,y; } rb_vec;
/* Exact original double-trig product, memoized only for identical binary32 inputs. */
rb_vec rb_vector_exact(float angle,float magnitude);
/* Exact existing coefficient memo, without allocation/replacement. RNE only. */
int rb_vector_cached_coefficients(float angle,double *cosine,double *sine);
typedef struct { int count1_low,count1_high,count2_low,count2_high; float speed_low,speed_high; } rb_rank_influence;
typedef struct {
 rb_mode mode; int count1,count2,type,color; float speed1,speed2,angle,angle_step;
 uint32_t flags; int spawn_sound;
 /* 0: verified empty program; 1: one DECELERATE then NONE; other rejected. */
 unsigned program;
} rb_descriptor;
typedef struct {
 rb_vec position,velocity; float angle,speed; uint32_t flags,age;
 unsigned state,spawn_ticks,decel_tick,decel_active; int type,color;
} rb_bullet;
typedef int (*rb_random)(void *,float *); /* [0,1), explicit host RNG */
/* Return 0 if ANM remains active, 1 if it completed, -1 if unavailable.
   Called before mutation with position AFTER the spawn drift for this tick. */
typedef int (*rb_spawn_done)(void *,unsigned slot,const rb_bullet *);
typedef void (*rb_sound)(void *,int sound,float x);
typedef struct {
 rb_bullet bullets[RB_CAPACITY]; unsigned cursor,active_count_snapshot;
 rb_random random; rb_spawn_done spawn_done; rb_sound sound; void *context;
 unsigned emitted,clipped; rb_status error;
} rb_pool;
typedef struct { unsigned deferred,has_pending; uint32_t pending_token; int interval,timer; } rb_shooter;
/* A token is an instruction identity, resolved ONLY at actual dispatch time. */
typedef rb_status (*rb_dispatch)(void *,uint32_t token);
/* One explicit foreground owner. Re-enable after raw pool replacement;
 * normal emit/release and managed driver commits maintain the bitmap. */
/* Audited native callback may mutate its context, but no bullet or transform. */
void rb_set_readonly_spawn(rb_spawn_done);
int rb_spawn_is_readonly(rb_spawn_done);
void rb_set_noop_sound(rb_sound);
int rb_sound_is_noop(rb_sound);
void rb_index_enable(rb_pool *);
void rb_index_forget(rb_pool *);
void rb_index_mark(rb_pool *,unsigned);
int rb_index_managed(const rb_pool *);
unsigned rb_index_state(const rb_pool *,unsigned);
unsigned rb_index_next(const rb_pool *,unsigned);
unsigned rb_index_previous(const rb_pool *,unsigned);
void rb_index_capture(const rb_pool *,uint32_t [RB_CAPACITY/32]);
unsigned rb_index_new_next(const rb_pool *,const uint32_t [RB_CAPACITY/32],unsigned,unsigned);
void rb_init(rb_pool *);
rb_rank_influence rb_initial_rank(void); /* spawnTemplate: +/-0.15, zero counts */
rb_status rb_apply_rank(rb_descriptor *,const rb_rank_influence *,int rank,int spell_active);
rb_status rb_interval(int base,int rank,int *result);
rb_status rb_emit(rb_pool *,const rb_descriptor *,rb_vec origin,rb_vec player,float frame_multiplier);
/* Internal bookkeeping observer after each committed birth. It may update
 * its own metadata only; pool mutation/reentry belongs to original host RNG
 * and sound callbacks, whose order is unchanged. NULL preserves rb_emit. */
rb_status rb_emit_observed(rb_pool *,const rb_descriptor *,rb_vec,rb_vec,float,
    void (*birth)(void *,rb_pool *,unsigned),void *birth_context);
rb_status rb_step(rb_pool *,float frame_multiplier,int scripted_freeze);
void rb_release(rb_pool *,unsigned slot); /* caller supplies collision/cull evidence */
/* Source full-slot memset only; retains cursor/counters/error/callbacks. */
void rb_clear_all_slots(rb_pool *);
rb_status rb_instruction(rb_shooter *,uint32_t token,int alive,rb_dispatch,void *);
rb_status rb_shooter_step(rb_shooter *,int alive,rb_dispatch,void *);
/* Delayed interval RNG is host-provided bounded integer, not generated here. */
rb_status rb_set_interval(rb_shooter *,int base,int rank,int initial_timer);
#endif

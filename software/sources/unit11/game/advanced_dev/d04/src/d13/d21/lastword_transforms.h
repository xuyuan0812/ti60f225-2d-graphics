#ifndef REFERENCE_BULLET_TRANSFORMS_LASTWORD_H
#define REFERENCE_BULLET_TRANSFORMS_LASTWORD_H
/* Reuse the frozen descriptor/program/state types. Never redefine v1 types. */
#include "../d11/bullet_transforms.h"

enum { RWBT_SET_CULL_DELAY=8192, RWBT_SET_SPRITE=16384,
       RWBT_PLAY_SOUND=524288 };

typedef struct {
 int active_age,collision_age,active_this_frame,wrap_timer,despawn_calls;float active_fraction,spawn_fraction,despawn_fraction,decel_fraction,vector_fraction,polar_fraction,direction_fraction,wait_fraction,wrap_fraction;float bounce_speed; int bounce_limit,bounces; int32_t cull_delay;
 uint16_t offscreen_frames;
 int spawn_type,spawn_color; int anm_type,additive,sprite_offset,collision_disabled,alpha,alpha_timer;float alpha_fraction;int saved_type,saved_color,scaled_sprite;
 uint32_t sprite_generation,last_cull_age;
 int cull_checked,cull_result;
} rwbt_extra;

typedef struct {
 rb_vec player; int player_valid; rb_pool base;
 unsigned emission_depth,emission_budget,child_patterns,child_clipped; int suppression_frames;
 rbt_state transforms[RB_CAPACITY];
 rwbt_extra extra[RB_CAPACITY];
} rwbt_pool;

void rwbt_init(rwbt_pool *);
/* Optional private-owner optimization. Programs must remain immutable except
 * through this module's emit/release/clear APIs, including callbacks. One owner
 * at a time; allocation failure keeps the original record reads. */
void rwbt_cache_programs(rwbt_pool *);
void rwbt_uncache_programs(rwbt_pool *);
rb_status rwbt_validate(const rb_descriptor *,const rbt_program *);
rb_status rwbt_emit(rwbt_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
typedef int (*rwbt_visit_fn)(void*,rwbt_pool*,unsigned);
rb_status rwbt_step_visit(rwbt_pool*,float,int,rwbt_visit_fn,void*);
rb_status rwbt_step(rwbt_pool *,float,int);
/* Source Deactivate retains offscreen_frames across slot reuse. */
void rwbt_release(rwbt_pool *,unsigned);
/* Only for a caller-proven source memset-clear, not ordinary deactivation. */
void rwbt_clear_slot(rwbt_pool *,unsigned);

/* Source inclusive playfield test. Width/height are the current loaded sprite's
   full dimensions, not collision radii. Returns -1 for invalid inputs. */
int rwbt_inside_playfield(const rb_bullet *,float width,float height);
typedef struct {float width,height,collision_x,collision_y;unsigned draw_bucket;} rwbt_metrics;
/* Source numeric template/loaded-sprite facts. No original artwork is exposed.
   Returns 0 for invalid type/color/sprite-index and leaves output unchanged. */
int rwbt_sprite_metrics(int type,int color,rwbt_metrics *);
int rwbt_slot_metrics(const rwbt_pool*,unsigned,rwbt_metrics*);
/* Call after step and before collisions with the current sprite's inside test.
   Returns 1 to release, 0 to retain, -1 for invalid input. Non-FIRED states do not
   cull; newly FIRED bullets cull before activeTimer increments. Same-age repeat calls are idempotent. Does not release the slot itself.
   The caller releases the slot after a return value of1. */
int rwbt_should_cull(rwbt_pool *,unsigned slot,int inside_playfield);
#endif

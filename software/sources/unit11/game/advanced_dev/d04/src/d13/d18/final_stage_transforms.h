#ifndef REFERENCE_BULLET_TRANSFORMS_FINAL_STAGE_H
#define REFERENCE_BULLET_TRANSFORMS_FINAL_STAGE_H
/* Reuse the frozen descriptor/program/state types. Never redefine v1 types. */
#include "../d11/bullet_transforms.h"

enum { R6BT_SET_CULL_DELAY=8192, R6BT_SET_SPRITE=16384,
       R6BT_PLAY_SOUND=524288 };

typedef struct {
 /* Keep fields used by every live bullet together; transform-only clocks are cold. */
 int active_age,collision_age,active_this_frame;float active_fraction;int32_t cull_delay;
 uint16_t offscreen_frames;
 uint32_t sprite_generation,last_cull_age;
 int cull_checked,cull_result;
 int spawn_type,spawn_color,wrap_timer,despawn_calls;
 float spawn_fraction,despawn_fraction,decel_fraction,vector_fraction,polar_fraction,direction_fraction,wait_fraction,wrap_fraction,bounce_speed;
 int bounce_limit,bounces;
} r6bt_extra;

typedef struct {
 rb_vec player; int player_valid; rb_pool base;
 rbt_state transforms[RB_CAPACITY];
 r6bt_extra extra[RB_CAPACITY];
 uint32_t program_cache[RB_CAPACITY/16]; /* 0: generic,1: blocked active,3: terminal */
 unsigned terminal_cache_enabled;
} r6bt_pool;

void r6bt_init(r6bt_pool *);
/* Optional native owner: programs/hooks may only change through this module.
 * Rebuild after raw edits. Ordinary initialized pools retain the generic path. */
void r6bt_cache_programs(r6bt_pool *);
rb_status r6bt_validate(const rb_descriptor *,const rbt_program *);
rb_status r6bt_emit(r6bt_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
typedef int (*r6bt_visit_fn)(void*,r6bt_pool*,unsigned);
rb_status r6bt_step_visit(r6bt_pool*,float,int,r6bt_visit_fn,void*);
rb_status r6bt_step(r6bt_pool *,float,int);
/* Source Deactivate retains offscreen_frames across slot reuse. */
void r6bt_release(r6bt_pool *,unsigned);
/* Only for a caller-proven source memset-clear, not ordinary deactivation. */
void r6bt_clear_slot(r6bt_pool *,unsigned);

/* Source inclusive playfield test. Width/height are the current loaded sprite's
   full dimensions, not collision radii. Returns -1 for invalid inputs. */
int r6bt_inside_playfield(const rb_bullet *,float width,float height);
typedef struct {float width,height,collision_x,collision_y;unsigned draw_bucket;} r6bt_metrics;
/* Source numeric template/loaded-sprite facts. No original artwork is exposed.
   Returns 0 for invalid type/color/sprite-index and leaves output unchanged. */
int r6bt_sprite_metrics(int type,int color,r6bt_metrics *);
int r6bt_slot_metrics(const r6bt_pool*,unsigned,r6bt_metrics*);
/* Call after step and before collisions with the current sprite's inside test.
   Returns 1 to release, 0 to retain, -1 for invalid input. Non-FIRED states do not
   cull; newly FIRED bullets cull before activeTimer increments. Same-age repeat calls are idempotent. Does not release the slot itself.
   The caller releases the slot after a return value of1. */
int r6bt_should_cull(r6bt_pool *,unsigned slot,int inside_playfield);
#endif

#ifndef REFERENCE_BULLET_TRANSFORMS_EXTRA_STAGE_H
#define REFERENCE_BULLET_TRANSFORMS_EXTRA_STAGE_H
/* Reuse the frozen descriptor/program/state types. Never redefine v1 types. */
#include "../d11/bullet_transforms.h"

enum { RXBT_SET_CULL_DELAY=8192, RXBT_SET_SPRITE=16384,
       RXBT_PLAY_SOUND=524288 };

typedef struct {
 int active_age,collision_age,active_this_frame,wrap_timer,despawn_calls;float active_fraction,spawn_fraction,despawn_fraction,decel_fraction,vector_fraction,polar_fraction,direction_fraction,wait_fraction,wrap_fraction;float bounce_speed; int bounce_limit,bounces; int32_t cull_delay;
 uint16_t offscreen_frames;
 int spawn_type,spawn_color;
 uint32_t sprite_generation,last_cull_age;
 int cull_checked,cull_result;
} rxbt_extra;

typedef struct {
 rb_vec player; int player_valid; rb_pool base;
 unsigned emission_depth,emission_budget,child_patterns,child_clipped; int suppression_frames;
 rbt_state transforms[RB_CAPACITY];
 rxbt_extra extra[RB_CAPACITY];
} rxbt_pool;

void rxbt_init(rxbt_pool *);
rb_status rxbt_validate(const rb_descriptor *,const rbt_program *);
rb_status rxbt_emit(rxbt_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
typedef int (*rxbt_visit_fn)(void*,rxbt_pool*,unsigned);
rb_status rxbt_step_visit(rxbt_pool*,float,int,rxbt_visit_fn,void*);
rb_status rxbt_step(rxbt_pool *,float,int);
/* Source Deactivate retains offscreen_frames across slot reuse. */
void rxbt_release(rxbt_pool *,unsigned);
/* Only for a caller-proven source memset-clear, not ordinary deactivation. */
void rxbt_clear_slot(rxbt_pool *,unsigned);

/* Source inclusive playfield test. Width/height are the current loaded sprite's
   full dimensions, not collision radii. Returns -1 for invalid inputs. */
int rxbt_inside_playfield(const rb_bullet *,float width,float height);
typedef struct {float width,height,collision_x,collision_y;unsigned draw_bucket;} rxbt_metrics;
/* Source numeric template/loaded-sprite facts. No original artwork is exposed.
   Returns 0 for invalid type/color/sprite-index and leaves output unchanged. */
int rxbt_sprite_metrics(int type,int color,rxbt_metrics *);
int rxbt_slot_metrics(const rxbt_pool*,unsigned,rxbt_metrics*);
/* Call after step and before collisions with the current sprite's inside test.
   Returns 1 to release, 0 to retain, -1 for invalid input. Non-FIRED states do not
   cull; newly FIRED bullets cull before activeTimer increments. Same-age repeat calls are idempotent. Does not release the slot itself.
   The caller releases the slot after a return value of1. */
int rxbt_should_cull(rxbt_pool *,unsigned slot,int inside_playfield);
#endif

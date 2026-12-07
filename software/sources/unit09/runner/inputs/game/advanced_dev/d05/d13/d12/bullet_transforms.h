#ifndef REFERENCE_BULLET_TRANSFORMS_V2_H
#define REFERENCE_BULLET_TRANSFORMS_V2_H
/* Reuse the frozen descriptor/program/state types. Never redefine v1 types. */
#include "../d11/bullet_transforms.h"

enum { RBT2_SET_CULL_DELAY=8192, RBT2_SET_SPRITE=16384,
       RBT2_PLAY_SOUND=524288 };

typedef struct {
 int32_t cull_delay;
 uint16_t offscreen_frames;
 int spawn_type,spawn_color;
 uint32_t sprite_generation,last_cull_age;
 int cull_checked,cull_result;
} rbt2_extra;

typedef struct {
 rb_pool base;
 rbt_state transforms[RB_CAPACITY];
 rbt2_extra extra[RB_CAPACITY];
} rbt2_pool;

void rbt2_init(rbt2_pool *);
rb_status rbt2_validate(const rb_descriptor *,const rbt_program *);
rb_status rbt2_emit(rbt2_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
rb_status rbt2_step(rbt2_pool *,float,int);
/* Source Deactivate retains offscreen_frames across slot reuse. */
void rbt2_release(rbt2_pool *,unsigned);
/* Only for a caller-proven source memset-clear, not ordinary deactivation. */
void rbt2_clear_slot(rbt2_pool *,unsigned);
/* Equivalent to clear_slot for every slot, retaining all pool metadata. */
void rbt2_clear_all_slots(rbt2_pool *);

/* Source inclusive playfield test. Width/height are the current loaded sprite's
   full dimensions, not collision radii. Returns -1 for invalid inputs. */
int rbt2_inside_playfield(const rb_bullet *,float width,float height);
typedef struct {float width,height,collision_x,collision_y;unsigned draw_bucket;} rbt2_metrics;
/* Source numeric template/loaded-sprite facts. No original artwork is exposed.
   Returns 0 for invalid type/color/sprite-index and leaves output unchanged. */
int rbt2_sprite_metrics(int type,int color,rbt2_metrics *);
/* Call after step and before collisions with the current sprite's inside test.
   Returns 1 to release, 0 to retain, -1 for invalid input. Spawn ticks do not
   cull. Same-age repeat calls are idempotent. Does not release the slot itself.
   The caller releases the slot after a return value of1. */
int rbt2_should_cull(rbt2_pool *,unsigned slot,int inside_playfield);
#endif

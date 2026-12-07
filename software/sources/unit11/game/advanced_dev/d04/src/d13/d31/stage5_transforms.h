#ifndef REFERENCE_BULLET_TRANSFORMS_STAGE5_H
#define REFERENCE_BULLET_TRANSFORMS_STAGE5_H
/* Reuse the frozen descriptor/program/state types. Never redefine v1 types. */
#include "../d11/bullet_transforms.h"

enum { R5BT_SET_CULL_DELAY=8192, R5BT_SET_SPRITE=16384,
       R5BT_PLAY_SOUND=524288 };

typedef struct {
 int vm_type,additive,collision_disabled,sprite_offset,alpha,alpha_timer,wrap_timer;
 float bounce_speed; int bounce_limit,bounces; int32_t cull_delay;
 uint16_t offscreen_frames;
 int spawn_type,spawn_color;
 uint32_t sprite_generation,last_cull_age;
 int cull_checked,cull_result;
} r5bt_extra;

typedef struct {
 rb_vec player; int player_valid; rb_pool base;
 rbt_state transforms[RB_CAPACITY];
 r5bt_extra extra[RB_CAPACITY];
} r5bt_pool;

int r5bt_reisen(r5bt_pool*,int,unsigned,float,float);
void r5bt_init(r5bt_pool *);
rb_status r5bt_validate(const rb_descriptor *,const rbt_program *);
rb_status r5bt_emit(r5bt_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
typedef int (*r5bt_visit_fn)(void*,unsigned);
/* Callback after per-slot motion/alpha, before age increment; may release slot. */
rb_status r5bt_step_visit(r5bt_pool*,float,int,r5bt_visit_fn,void*);
rb_status r5bt_step(r5bt_pool *,float,int);
/* Source Deactivate retains offscreen_frames across slot reuse. */
void r5bt_release(r5bt_pool *,unsigned);
/* Only for a caller-proven source memset-clear, not ordinary deactivation. */
void r5bt_clear_slot(r5bt_pool *,unsigned);

/* Source inclusive playfield test. Width/height are the current loaded sprite's
   full dimensions, not collision radii. Returns -1 for invalid inputs. */
int r5bt_inside_playfield(const rb_bullet *,float width,float height);
typedef struct {float width,height,collision_x,collision_y;unsigned draw_bucket;} r5bt_metrics;
/* Source numeric template/loaded-sprite facts. No original artwork is exposed.
   Returns 0 for invalid type/color/sprite-index and leaves output unchanged. */
int r5bt_sprite_metrics(int type,int color,r5bt_metrics *);
int r5bt_slot_metrics(const r5bt_pool*,unsigned,r5bt_metrics*);
/* Call after step and before collisions with the current sprite's inside test.
   Returns 1 to release, 0 to retain, -1 for invalid input. Non-FIRED states do not
   cull; newly FIRED bullets cull before activeTimer increments. Same-age repeat calls are idempotent. Does not release the slot itself.
   The caller releases the slot after a return value of1. */
int r5bt_should_cull(r5bt_pool *,unsigned slot,int inside_playfield);
#endif

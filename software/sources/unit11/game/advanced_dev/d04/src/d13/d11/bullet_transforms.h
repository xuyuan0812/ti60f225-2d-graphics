#ifndef REFERENCE_BULLET_TRANSFORMS_H
#define REFERENCE_BULLET_TRANSFORMS_H
#include "../d10/bullet_patterns.h"
typedef struct {float a,b;int32_t duration,repeat;uint32_t kind;int32_t allow_while_active;} rbt_record;
typedef struct {rbt_record records[18];uint32_t start_index;int transform_sound;} rbt_program;
typedef struct {
 rbt_program program;uint32_t index,active;
 int32_t vector_timer,polar_timer,direction_timer,decel_timer,wait_timer,completed;
 rbt_record vector,polar,direction;rb_vec acceleration;
} rbt_state;
typedef struct {rb_pool base;rbt_state transforms[RB_CAPACITY];} rbt_pool;
void rbt_init(rbt_pool *);
rb_status rbt_validate(const rb_descriptor *,const rbt_program *);
rb_status rbt_emit(rbt_pool *,const rb_descriptor *,const rbt_program *,rb_vec,rb_vec,float);
rb_status rbt_step(rbt_pool *,float,int);
void rbt_release(rbt_pool *,unsigned);
/* This subset has no aimed-direction opcode: player dependence belongs to rb_emit aim modes. */
#endif

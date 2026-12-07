#ifndef REFERENCE_LASTWORD_CLOCK_H
#define REFERENCE_LASTWORD_CLOCK_H
#include "../d16/motion.h"
#include <stdint.h>
/* Supported dt: 0,.25,.5,1. Parts APIs assume forceExtraTimerStep=0.
   All fallible mutators are transactional. Integer comparisons use current. */
typedef struct { int previous; float subFrame; int current; } rwc_timer;
int rwc_tick_parts(int *current,float *fraction,float dt);
int rwc_inc_parts(int *current,float *fraction,int amount,float dt);
int rwc_dec_parts(int *current,float *fraction,int amount,float dt);
float rwc_value(int current,float fraction);
void rwc_assign(rwc_timer *timer,int value);
int rwc_tick(rwc_timer *timer,float dt);
int rwc_increment(rwc_timer *timer,int amount,float dt,int force_extra);
int rwc_decrement(rwc_timer *timer,int amount,float dt,int force_extra);
int rwc_has_ticked(const rwc_timer *timer);
/* Reset remaining_fraction after EVERY motion setter/reset. True pause omits
   this entire call. skip_integration still runs source movement update. */
int rwc_motion_tick(rm_motion *m,float *remaining_fraction,float dt,int skip_integration);
/* Fixed-width storage entry points. Preserve transactional failure semantics. */
int rwc_tick_parts_i32(int32_t *current,float *fraction,float dt);
int rwc_dec_parts_i32(int32_t *current,float *fraction,int amount,float dt);
#endif

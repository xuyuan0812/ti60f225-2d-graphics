#ifndef REFERENCE_FRACTIONAL_CLOCK_H
#define REFERENCE_FRACTIONAL_CLOCK_H
#include "../d16/motion.h"
#include <stdint.h>
/* Supported dt: 0,.25,.5,1. Parts APIs assume forceExtraTimerStep=0.
   All fallible mutators are transactional. Integer comparisons use current. */
typedef struct { int previous; float subFrame; int current; } rfc_timer;
int rfc_tick_parts(int *current,float *fraction,float dt);
int rfc_inc_parts(int *current,float *fraction,int amount,float dt);
int rfc_dec_parts(int *current,float *fraction,int amount,float dt);
float rfc_value(int current,float fraction);
void rfc_assign(rfc_timer *timer,int value);
int rfc_tick(rfc_timer *timer,float dt);
int rfc_increment(rfc_timer *timer,int amount,float dt,int force_extra);
int rfc_decrement(rfc_timer *timer,int amount,float dt,int force_extra);
int rfc_has_ticked(const rfc_timer *timer);
/* Reset remaining_fraction after EVERY motion setter/reset. True pause omits
   this entire call. skip_integration still runs source movement update. */
int rfc_motion_tick(rm_motion *m,float *remaining_fraction,float dt,int skip_integration);
/* Fixed-width storage entry points. Preserve transactional failure semantics. */
int rfc_tick_parts_i32(int32_t *current,float *fraction,float dt);
int rfc_dec_parts_i32(int32_t *current,float *fraction,int amount,float dt);
#endif

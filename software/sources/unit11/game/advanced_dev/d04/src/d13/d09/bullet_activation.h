#ifndef REFERENCE_BULLET_ACTIVATION_H
#define REFERENCE_BULLET_ACTIVATION_H
#include "../d10/bullet_patterns.h"
/* Unit-clock timing only. Returns 0 for invalid type/color/state. */
unsigned ra_completion_calls(int type,int color,unsigned state);
int ra_script_index(int type,unsigned state);
/* Drop-in rb_pool.spawn_done. Context deliberately untouched: game may use it
   for RNG/sound. Requires ordinary unpaused ANM VM, no pending interrupt,
   and exactly one callback per bullet update. b->spawn_ticks counts PRIOR calls.
   No globals, hidden slot state, original script bytes, or rendering assets. */
int ra_spawn_done(void *game_context,unsigned slot,const rb_bullet *b);
/* Explicit checked variant for hosts exposing VM flags. Nonzero flags reject
   rather than approximate: interrupted/paused clocks need a persistent VM. */
int ra_spawn_done_checked(const rb_bullet *b,int flag19,int pending_interrupt);
#endif

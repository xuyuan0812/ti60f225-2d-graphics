#ifndef REFERENCE_STAGE4B_HOST_H
#define REFERENCE_STAGE4B_HOST_H
#include "stage4b.h"
/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*r4h_message_fn)(void*,int action,int value);
typedef struct {r4b_state*program;unsigned pc[2],clock[2],wall_tick,spawned,skipped,pool_dropped;int events[4],ended[2],blocked[2],error;r4h_message_fn message;void*context;} r4h_state;
int r4h_init(r4h_state*,r4b_state*,r4h_message_fn,void*);
/* Timeline0→timeline1, synchronous spawn age0. No actor/bullet movement here. */
int r4h_timelines(r4h_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call r4b_tick_slot itself after r4h_timelines. */
int r4h_step(r4h_state*,r4b_damage_fn,void*);
#endif

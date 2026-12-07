#ifndef REFERENCE_STAGE3_HOST_H
#define REFERENCE_STAGE3_HOST_H
#include "stage3.h"
/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*r3h_message_fn)(void*,int action,int value);
typedef struct {r3p_state*program;unsigned pc[4],clock[4],wall_tick,spawned,skipped,pool_dropped;int events[4],ended[4],blocked[4],error;r3h_message_fn message;void*context;} r3h_state;
int r3h_init(r3h_state*,r3p_state*,r3h_message_fn,void*);
/* Timeline0→timeline1→timeline2→timeline3, synchronous spawn age0. No actor/bullet movement here. */
int r3h_timelines(r3h_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call r3p_tick_slot itself after r3h_timelines. */
int r3h_step(r3h_state*,r3p_damage_fn,void*);
#endif

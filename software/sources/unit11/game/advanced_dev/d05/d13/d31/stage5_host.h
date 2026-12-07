#ifndef REFERENCE_STAGE5_HOST_H
#define REFERENCE_STAGE5_HOST_H
#include "stage5.h"
/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*r5h_message_fn)(void*,int action,int value);
typedef struct {r5p_state*program;unsigned pc[1],clock[1],wall_tick,spawned,skipped,pool_dropped;int events[4],ended[1],blocked[1],error;r5h_message_fn message;void*context;} r5h_state;
int r5h_init(r5h_state*,r5p_state*,r5h_message_fn,void*);
/* Timeline0→timeline1, synchronous spawn age0. No actor/bullet movement here. */
int r5h_timelines(r5h_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call r5p_tick_slot itself after r5h_timelines. */
int r5h_step(r5h_state*,r5p_damage_fn,void*);
#endif

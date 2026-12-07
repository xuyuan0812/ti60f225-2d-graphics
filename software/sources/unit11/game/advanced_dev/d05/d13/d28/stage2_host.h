#ifndef REFERENCE_STAGE2_HOST_H
#define REFERENCE_STAGE2_HOST_H
#include "stage2.h"
/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*rsh_message_fn)(void*,int action,int value);
typedef struct {rsp_state*program;unsigned pc[2],clock[2],wall_tick,spawned,skipped,pool_dropped;int events[4],ended[2],blocked[2],error;rsh_message_fn message;void*context;} rsh_state;
int rsh_init(rsh_state*,rsp_state*,rsh_message_fn,void*);
/* Timeline0→timeline1, synchronous spawn age0. No actor/bullet movement here. */
int rsh_timelines(rsh_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call rsp_tick_slot itself after rsh_timelines. */
int rsh_step(rsh_state*,rsp_damage_fn,void*);
#endif

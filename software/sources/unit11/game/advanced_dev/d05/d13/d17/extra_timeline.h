#ifndef REFERENCE_EXTRA_STAGE_HOST_H
#define REFERENCE_EXTRA_STAGE_HOST_H
#include "extra_stage.h"

/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*rxh_message_fn)(void*,int action,int value);
typedef struct {rxp_state*program;float clock_fraction[4];unsigned pc[4],clock[4],wall_tick,spawned,skipped,pool_dropped;int events[4],ended[4],blocked[4],error;rxh_message_fn message;void*context;} rxh_state;
int rxh_init(rxh_state*,rxp_state*,rxh_message_fn,void*);
/* Timeline0→timeline1, synchronous spawn age0. No actor/bullet movement here. */
int rxh_timelines(rxh_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call rxp_tick_slot itself after rxh_timelines. */
int rxh_step(rxh_state*,rxp_damage_fn,void*);
/* ECL completion is not stage clear. Actual MSG END_STAGE is host-owned. */
int rxh_all_lanes_ended(const rxh_state*);
#endif

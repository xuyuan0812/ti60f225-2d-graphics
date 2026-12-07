#ifndef REFERENCE_FINAL_STAGE_HOST_H
#define REFERENCE_FINAL_STAGE_HOST_H
#include "final_stage.h"
#include "final_route.h"
/* START=0: value is source MsgRead table entry. WAIT=1: value ignored.
   START returns1 success; WAIT returns1 busy,0 done; -1 unavailable.
   Must implement actual selected character MSG, not invented wall timers. */
typedef int (*r6h_message_fn)(void*,int action,int value);
typedef struct {r6p_state*program;float clock_fraction[4];unsigned pc[4],clock[4],wall_tick,spawned,skipped,pool_dropped;r6_finish finish;int events[4],ended[4],blocked[4],error;r6h_message_fn message;void*context;} r6h_state;
int r6h_init(r6h_state*,r6p_state*,r6h_message_fn,void*);
/* Timeline0→timeline1, synchronous spawn age0. No actor/bullet movement here. */
int r6h_timelines(r6h_state*);
/* Convenience real slot scan; host owns player/shots/item/bullet ordering and
   may instead call r6p_tick_slot itself after r6h_timelines. */
int r6h_step(r6h_state*,r6p_damage_fn,void*);
int r6h_end_stage(r6h_state*);
int r6h_transition(r6h_state*,int,int,int);
int r6h_finished(const r6h_state*);
#endif

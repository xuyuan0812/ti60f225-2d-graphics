#ifndef REFERENCE_LASTWORD_TIMELINE_H
#define REFERENCE_LASTWORD_TIMELINE_H
#include "lastword.h"
typedef struct {rwp_state*program;float clock_fraction[4];unsigned pc[4],clock[4],wall_tick,spawned,skipped,pool_dropped;int ended[4],blocked[4],error,retry_requested;} rwh_state;
int rwh_init(rwh_state*,rwp_state*);
int rwh_timelines(rwh_state*);
int rwh_step(rwh_state*,rwp_damage_fn,void*);
int rwh_all_lanes_ended(const rwh_state*);
#endif

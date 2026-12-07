#ifndef REFERENCE_FINAL_MESSAGE_H
#define REFERENCE_FINAL_MESSAGE_H
#include "final_stage.h"
typedef int (*r6m_effect_fn)(void*,unsigned,int);
typedef struct {r6p_route route;int clock_time;unsigned requested_index,pc,timer,pause,wait_threshold,ignore_wait,source_offset;float timer_fraction;int index,active,skippable,results,end_stage,halted,error;r6m_effect_fn effect;void*context;} r6m_state;
int r6m_init(r6m_state*,r6p_route,r6m_effect_fn,void*);
int r6m_start(r6m_state*,unsigned);
int r6m_step(r6m_state*,int,int,int);
int r6m_step_dt(r6m_state*,int,int,int,float);
int r6m_waiting(const r6m_state*);
int r6m_timeline_message(void*,int,int);
#endif

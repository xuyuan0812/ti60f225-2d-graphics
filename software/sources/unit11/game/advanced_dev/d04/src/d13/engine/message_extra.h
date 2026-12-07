#ifndef CAMPAIGN_EXTRA_MESSAGE_H
#define CAMPAIGN_EXTRA_MESSAGE_H

typedef int (*rxm_effect_fn)(void*,unsigned,int);
typedef struct {unsigned requested_index,pc,timer,pause,wait_threshold,ignore_wait,source_offset;float timer_fraction;int index,active,skippable,results,end_stage,halted,error;rxm_effect_fn effect;void*context;} rxm_state;
int rxm_init(rxm_state*,rxm_effect_fn,void*);
int rxm_start(rxm_state*,unsigned);
int rxm_step(rxm_state*,int,int,int);
int rxm_step_dt(rxm_state*,int,int,int,float);
int rxm_waiting(const rxm_state*);
int rxm_timeline_message(void*,int,int);
#endif

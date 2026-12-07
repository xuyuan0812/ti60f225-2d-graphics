#include "message_extra.h"
#include <string.h>
#include "presentation_pacing.h"
#include <limits.h>
#include <stdint.h>
#include "../d19/fractional_clock.h"
typedef struct {unsigned tick,op;int value;unsigned offset;} rxm_fact;
typedef struct {const rxm_fact*facts;unsigned count;} rxm_table;
#include "message_extra_facts.inc"
static const rxm_table*table(const rxm_state*m,unsigned index){(void)m;return index<3?&tables_extra[index]:0;}
static int effect(rxm_state*m,unsigned op,int value){if(!m->effect(m->context,op,value)){m->error=1;return 0;}return 1;}
int rxm_init(rxm_state*m,rxm_effect_fn fn,void*ctx){if(!m||!fn)return 0;memset(m,0,sizeof*m);m->index=-1;m->effect=fn;m->context=ctx;return 1;}
int rxm_start(rxm_state*m,unsigned index){if(!m||m->error)return 0;const rxm_table*t=table(m,index);if(!t)return 0;rxm_effect_fn fn=m->effect;void*ctx=m->context;memset(m,0,sizeof*m);m->effect=fn;m->context=ctx;m->requested_index=index;m->index=(int)index;m->active=1;m->skippable=1;m->wait_threshold=6;m->source_offset=t->facts[0].offset;if(!effect(m,256,(int)index))return 0;campaign_dialogue_begin(m,index<2);return 1;}
int rxm_waiting(const rxm_state*m){if(!m||m->error)return -1;return m->active&&!m->ignore_wait;}
int rxm_timeline_message(void*ctx,int action,int value){rxm_state*m=ctx;if(action==0)return value>=0&&rxm_start(m,(unsigned)value)?1:-1;if(action==1)return rxm_waiting(m);return -1;}
int rxm_step(rxm_state*m,int advance,int skip,int dying){return rxm_step_dt(m,advance,skip,dying,1);}
int rxm_step_dt(rxm_state*m,int advance,int skip,int dying,float dt){
 if(!m||m->error||!(dt==0||dt==.25f||dt==.5f||dt==1))return 0;if(!m->active)return 1;
 const rxm_table*t=table(m,(unsigned)m->index);if(!t){m->error=1;return 0;}const rxm_fact*facts=t->facts;unsigned count=t->count;
 if(m->pc>=count){m->error=1;return 0;}if(m->ignore_wait)--m->ignore_wait;
 if(m->skippable&&skip){m->timer=facts[m->pc].tick;m->timer_fraction=0;}
 if(!dying&&!effect(m,257,0))return 0;
 if(m->halted||campaign_dialogue_waiting(m))return 1;
 /* Only message presentation time is collapsed; game clocks still step normally. */
 while(m->pc<count){
  const rxm_fact*f=&facts[m->pc];m->timer=f->tick;m->source_offset=f->offset;
  switch(f->op){
  case 0:m->active=0;m->index=-1;return 1;
  case 3:case 8:case 16:case 19:case 20:m->pause=0;break;
  case 4:m->pause=0;break;
  case 6:++m->ignore_wait;break;
  case 9:m->results=1;break;
  case 10:m->halted=1;goto scripts;
  case 11:if(!m->end_stage){if(!effect(m,11,f->value))return 0;m->end_stage=1;}m->halted=1;goto scripts;
  case 13:m->skippable=f->value!=0;break;
  case 1:case 2:case 5:case 7:case 12:case 14:case 15:case 17:case 18:break;
  default:m->error=1;return 0;
  }
  if(!effect(m,f->op,f->value))return 0;++m->pc;
 }
 if(m->pc>=count||m->timer==UINT_MAX){m->error=1;return 0;}int timer=(int)m->timer;if(m->timer>INT_MAX||!rfc_tick_parts(&timer,&m->timer_fraction,dt)){m->error=1;return 0;}m->timer=(unsigned)timer;
scripts:
 if(m->timer<60&&m->skippable&&skip){m->timer=60;m->timer_fraction=0;}return 1;
}

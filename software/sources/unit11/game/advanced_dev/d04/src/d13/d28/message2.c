#include "message2.h"
#include <string.h>
#include "../engine/presentation_pacing.h"
#include <limits.h>
typedef struct {unsigned tick,op;int value;unsigned offset;} rsm_fact;
#include "message2_facts.inc"
static int effect(rsm_state*m,unsigned op,int value){if(!m->effect(m->context,op,value)){m->error=1;return 0;}return 1;}
int rsm_init(rsm_state*m,rsm_effect_fn fn,void*ctx){if(!m||!fn)return 0;memset(m,0,sizeof*m);m->index=-1;m->effect=fn;m->context=ctx;return 1;}
int rsm_start(rsm_state*m,unsigned index){if(!m||m->error||index>1)return 0;rsm_effect_fn fn=m->effect;void*ctx=m->context;memset(m,0,sizeof*m);m->effect=fn;m->context=ctx;m->index=(int)index;m->active=1;m->skippable=1;m->wait_threshold=6;if(!effect(m,256,(int)index))return 0;campaign_dialogue_begin(m,index==0);return 1;}
int rsm_waiting(const rsm_state*m){if(!m||m->error)return -1;return m->active&&!m->ignore_wait;}
int rsm_timeline_message(void*ctx,int action,int value){rsm_state*m=ctx;if(action==0)return value>=0&&rsm_start(m,(unsigned)value)?1:-1;if(action==1)return rsm_waiting(m);return -1;}
int rsm_step(rsm_state*m,int advance,int skip,int dying){
 if(!m||m->error)return 0;if(!m->active)return 1;
 const rsm_fact*facts=m->index?message1:message0;unsigned count=m->index?sizeof message1/sizeof*message1:sizeof message0/sizeof*message0;
 if(m->pc>=count){m->error=1;return 0;}if(m->ignore_wait)--m->ignore_wait;
 if(m->skippable&&skip)m->timer=facts[m->pc].tick;
 if(!dying&&!effect(m,257,0))return 0;
 if(m->halted||campaign_dialogue_waiting(m))return 1;
 /* Only message presentation time is collapsed; game clocks still step normally. */
 while(m->pc<count){
  const rsm_fact*f=&facts[m->pc];m->timer=f->tick;m->source_offset=f->offset;
  switch(f->op){
  case 0:m->active=0;m->index=-1;return 1;
  case 3:case 8:case 16:case 19:case 20:m->pause=0;break;
  case 4:m->pause=0;break;
  case 6:++m->ignore_wait;break;
  case 9:m->results=1;break;
  case 10:case 11:m->halted=1;goto scripts; /* Stage2 advances by results, NOT op11. */
  case 13:m->skippable=f->value!=0;break;
  case 1:case 2:case 5:case 7:case 12:case 14:case 15:case 17:case 18:break;
  default:m->error=1;return 0;
  }
  if(!effect(m,f->op,f->value))return 0;++m->pc;
 }
 if(m->pc>=count||m->timer==UINT_MAX){m->error=1;return 0;}++m->timer;
scripts:
 if(m->timer<60&&m->skippable&&skip)m->timer=60;return 1;
}

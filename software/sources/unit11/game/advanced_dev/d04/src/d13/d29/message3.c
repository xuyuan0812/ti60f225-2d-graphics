#include "message3.h"
#include <string.h>
#include "../engine/presentation_pacing.h"
#include <limits.h>
typedef struct {unsigned tick,op;int value;unsigned offset;} r3m_fact;
#include "message3_facts.inc"
static int effect(r3m_state*m,unsigned op,int value){if(!m->effect(m->context,op,value)){m->error=1;return 0;}return 1;}
int r3m_init(r3m_state*m,r3m_effect_fn fn,void*ctx){if(!m||!fn)return 0;memset(m,0,sizeof*m);m->index=-1;m->effect=fn;m->context=ctx;return 1;}
int r3m_start(r3m_state*m,unsigned index){if(!m||m->error||index>3)return 0;r3m_effect_fn fn=m->effect;void*ctx=m->context;memset(m,0,sizeof*m);m->effect=fn;m->context=ctx;m->index=(int)index;m->active=1;m->skippable=1;m->wait_threshold=6;if(!effect(m,256,(int)index))return 0;campaign_dialogue_begin(m,index!=1);return 1;}
int r3m_waiting(const r3m_state*m){if(!m||m->error)return -1;return m->active&&!m->ignore_wait;}
int r3m_timeline_message(void*ctx,int action,int value){r3m_state*m=ctx;if(action==0)return value>=0&&r3m_start(m,(unsigned)value)?1:-1;if(action==1)return r3m_waiting(m);return -1;}
int r3m_step(r3m_state*m,int advance,int skip,int dying){
 if(!m||m->error)return 0;if(!m->active)return 1;
 if(m->index<0||m->index>3){m->error=1;return 0;} const r3m_fact*facts=message_tables[m->index];unsigned count=message_counts[m->index];
 if(m->pc>=count){m->error=1;return 0;}if(m->ignore_wait)--m->ignore_wait;
 if(m->skippable&&skip)m->timer=facts[m->pc].tick;
 if(!dying&&!effect(m,257,0))return 0;
 if(m->halted||campaign_dialogue_waiting(m))return 1;
 /* Only message presentation time is collapsed; game clocks still step normally. */
 while(m->pc<count){
  const r3m_fact*f=&facts[m->pc];m->timer=f->tick;m->source_offset=f->offset;
  switch(f->op){
  case 0:m->active=0;m->index=-1;return 1;
  case 3:case 8:case 16:case 19:case 20:m->pause=0;break;
  case 4:m->pause=0;break;
  case 6:++m->ignore_wait;break;
  case 9:m->results=1;break;
  case 10:case 11:m->halted=1;goto scripts; /* Stage3 advances by results, NOT op11. */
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

#include "message5.h"
#include <string.h>
#include "../engine/presentation_pacing.h"
#include <limits.h>
typedef struct {unsigned tick,op;int value;unsigned offset;} r5m_fact;
#include "message5_facts.inc"
static int effect(r5m_state*m,unsigned op,int value){if(!m->effect(m->context,op,value)){m->error=1;return 0;}return 1;}
int r5m_init(r5m_state*m,r6_route_profile*profile,r6_route_choice*route,r5m_effect_fn fn,void*ctx){if(!m||!fn||!profile||!route)return 0;memset(m,0,sizeof*m);m->profile=profile;m->route=route;m->index=-1;m->effect=fn;m->context=ctx;return 1;}
int r5m_start(r5m_state*m,unsigned index){
 if(!m||m->error)return 0;
 if(index==10){if(!r6_route_initial(m->profile,m->route))return 0;index=(unsigned)m->route->message_index;}
 if(index>3)return 0;
 r5m_effect_fn fn=m->effect;void*ctx=m->context;r6_route_profile*profile=m->profile;r6_route_choice*route=m->route;
 int up=m->previous_up,down=m->previous_down;
 memset(m,0,sizeof*m);m->profile=profile;m->route=route;m->previous_up=up;m->previous_down=down;m->effect=fn;m->context=ctx;m->index=(int)index;m->active=1;m->skippable=1;m->wait_threshold=6;if(!effect(m,256,(int)index))return 0;campaign_dialogue_begin(m,index==0);return 1;
}
int r5m_waiting(const r5m_state*m){if(!m||m->error)return -1;return m->active&&!m->ignore_wait;}
int r5m_timeline_message(void*ctx,int action,int value){r5m_state*m=ctx;if(action==0)return value>=0&&r5m_start(m,(unsigned)value)?1:-1;if(action==1)return r5m_waiting(m);return -1;}
int r5m_step(r5m_state*m,int advance,int skip,int dying,int up,int down){
 if(!m)return 0;int up_edge=up&&!m->previous_up,down_edge=down&&!m->previous_down;m->previous_up=up;m->previous_down=down;
 if(!m||m->error)return 0;if(!m->active)return 1;
 if(m->index<0||m->index>3){m->error=1;return 0;} const r5m_fact*facts=message_tables[m->index];unsigned count=message_counts[m->index];
 if(m->pc>=count){m->error=1;return 0;}if(m->ignore_wait)--m->ignore_wait;
 if(m->skippable&&skip)m->timer=facts[m->pc].tick;
 if(!dying&&!effect(m,257,0))return 0;
 if(m->halted||campaign_dialogue_waiting(m))return 1;
 /* Only message presentation time is collapsed; game clocks still step normally. */
 while(m->pc<count){
  const r5m_fact*f=&facts[m->pc];m->timer=f->tick;m->source_offset=f->offset;
  switch(f->op){
  case 21:
   if(up_edge)m->route->selected_option=0;if(down_edge)m->route->selected_option=1;
   if(!advance||m->pause<60){if(m->pause>=(unsigned)f->value)m->wait_threshold=30;else{++m->pause;goto scripts;}}break;
  case 22:{int selected=m->route->selected_option;if(!r6_route_commit(m->route,selected)||!effect(m,22,selected)||!r5m_start(m,(unsigned)selected+1))return 0;return r5m_step(m,advance,skip,dying,up,down);}
  case 0:m->active=0;m->index=-1;return 1;
  case 3:case 8:case 16:case 19:case 20:m->pause=0;break;
  case 4:m->pause=0;break;
  case 6:++m->ignore_wait;break;
  case 9:m->results=1;break;
  case 10:case 11:m->halted=1;goto scripts; /* Stage5 advances by results, NOT op11. */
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

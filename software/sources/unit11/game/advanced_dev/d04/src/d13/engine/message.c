#include "message.h"
#include "presentation_pacing.h"
#include "../d26/shared_time.h"
#include <string.h>
typedef struct {unsigned tick,op;int value;} MsgFact;
#include "message1_facts.inc"
static const void *preparation_owner;
static unsigned preparation_steps;
volatile uint32_t target_boss_wait_active,target_boss_wait_remaining;
void campaign_dialogue_reset(void){preparation_owner=0;preparation_steps=0;target_boss_wait_active=target_boss_wait_remaining=0;}
void campaign_dialogue_begin(const void *owner,int before_boss){
 campaign_dialogue_reset();
 if(before_boss){preparation_owner=owner;preparation_steps=300;target_boss_wait_active=1;target_boss_wait_remaining=5;}
}
void campaign_dialogue_tick(void){
 if(preparation_steps)--preparation_steps;
 target_boss_wait_active=preparation_steps!=0;target_boss_wait_remaining=(preparation_steps+59)/60;
}
int campaign_dialogue_waiting(const void *owner){return preparation_owner==owner&&preparation_steps!=0;}
void campaign_message_start(CampaignMessage*m){memset(m,0,sizeof*m);m->active=1;m->skippable=1;m->wait_threshold=6;campaign_dialogue_begin(m,0);}
int campaign_message_step(CampaignMessage*m,int advance,int skip){return campaign_message_step_dt(m,advance,skip,1);}
int campaign_message_step_dt(CampaignMessage*m,int advance,int skip,float dt){
 if(!m||m->error)return 0;if(!rst_rate_valid(dt)){m->error=1;return 0;}if(!m->active||m->halted)return 1;
 if(m->pc>=sizeof message1/sizeof*message1){m->error=1;return 0;}
 if(m->skippable&&skip){m->timer=message1[m->pc].tick;m->timer_fraction=0;}
 /* Skip presentation time and text waits, preserving result/control opcodes. */
 while(m->pc<sizeof message1/sizeof*message1){
  const MsgFact*f=message1+m->pc;
  m->timer=f->tick;
  switch(f->op){
  case 0:m->active=0;return 1;
  case 3:case 8:case 16:case 19:case 20:m->pause=0;break;
  case 4:m->pause=0;break;
  case 9:m->results=1;break;
  case 10:case 11:m->halted=1;goto scripts; /* stage1 op11 is not transition */
  case 13:m->skippable=f->value!=0;break;
  case 21:case 22:m->error=1;return 0;
  default:break; /* source visual-only record, no invented animation waits */
  }
  if(++m->pc>=sizeof message1/sizeof*message1){m->error=1;return 0;}
 }
 if(!rst_tick_unsigned(&m->timer,&m->timer_fraction,dt)){m->error=1;return 0;}
scripts:
 if(m->timer<60&&m->skippable&&skip){m->timer=60;m->timer_fraction=0;}
 return 1;
}

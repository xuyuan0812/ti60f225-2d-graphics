#ifndef CAMPAIGN_SOURCE_SCREEN_PULSE_H
#define CAMPAIGN_SOURCE_SCREEN_PULSE_H
#include <stdint.h>
#include <string.h>
#include "../d26/shared_time.h"
/* CalcArcadePulse source431-456. CALC3/DRAW21. Full pause omits tick.
   No scripted/deathbomb freeze. Trigger atEnemy11 starts alpha0; first calc next3.
   Repeat boundary draws zero, resets timer, then increments, exactly as source. */
typedef struct {int active,duration,repeats,timer,alpha;float fraction;uint32_t color;} CampaignPulse;
static inline int campaign_pulse_start(CampaignPulse*p,int duration,int repeats,uint32_t color){
 if(!p||duration<0||repeats<=0)return 0;
 memset(p,0,sizeof(*p));p->active=1;p->duration=duration;p->repeats=repeats;p->color=color;return 1;
}
static inline int campaign_pulse_tick(CampaignPulse*p,float dt,int counter){
 if(!p||!rst_rate_valid(dt)||!rst_fraction_valid(p->fraction))return 0;
 if(!p->active)return 1;
 if(counter){p->active=0;p->alpha=0;return 1;}
 if(p->timer<p->duration){int alpha=(int)((p->color>>24)&255u);p->alpha=alpha-(int)(((float)p->timer+p->fraction)*(float)alpha/(float)p->duration);if(p->alpha<0)p->alpha=0;}
 else{p->alpha=0;--p->repeats;if(p->repeats<=0){p->active=0;return 1;}p->timer=0;p->fraction=0;}
 return rst_tick(&p->timer,&p->fraction,dt);
}
static inline unsigned campaign_pulse_remaining(const CampaignPulse*p){return p&&p->active&&p->timer<p->duration?(unsigned)(p->duration-p->timer):0;}
#endif

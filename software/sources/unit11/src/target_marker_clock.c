#include "target_marker_clock.h"
#include <math.h>
static double square(double x)
{volatile double exponent=2.0;return pow(x,exponent);}
void target_marker_clock_reset(TargetMarkerClock *s)
{if(s)*s=(TargetMarkerClock){0};}
void target_marker_clock_observe(TargetMarkerClock *s,int has_game,uint32_t tick,int focus)
{
 if(!s)return;
 if(!has_game){target_marker_clock_reset(s);return;}
 if(s->seen&&tick<s->last_tick)target_marker_clock_reset(s);
 if(s->seen&&tick==s->last_tick)return; /* paused/repeated presentation */
 unsigned focused=focus!=0;
 if(focused!=s->focus){
  s->focus=focused;s->edge_tick=tick;s->edge_valid=1;
  s->start_alpha=focused?0:s->alpha;
 }
 if(s->edge_valid){
  double elapsed=(double)tick-(double)s->edge_tick+1;
  if(s->focus){double ratio=elapsed/20.0;s->alpha=ratio>=1?1:square(ratio);}
  else{double ratio=elapsed/30.0;s->alpha=ratio>=1?0:s->start_alpha*(1-square(ratio));}
 }
 s->last_tick=tick;s->seen=1;
}
unsigned target_marker_clock_alpha8(const TargetMarkerClock *s)
{
 if(!s)return 0;
 double v=s->alpha*255.0;
 if(v<=0)return 0;
 if(v>=255)return 255;
 unsigned n=(unsigned)v;double f=v-n;
 return n+(f>.5||(f==.5&&(n&1)));
}

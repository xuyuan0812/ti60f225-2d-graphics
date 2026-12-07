#ifndef REFERENCE_SHARED_GAUGE_H
#define REFERENCE_SHARED_GAUGE_H
#include "shared_time.h"
#include "../d15/accounting.h"
static inline int rst_gauge_tick(RcaGauge*g,float*rf,float*df,int dialog,int transition,int shot,int focus,float dt){int d=0;if(!g||!rf||!df||!rst_fraction_valid(*rf)||!rst_fraction_valid(*df)||!rst_rate_valid(dt)||g->ramp<0||g->delay<0)return 0;if(dialog||transition<30||g->bomb)return 1;if(shot>=0){if(g->delay>0){if(!rst_decrement(&g->delay,df,dt))return 0;}else{float ramp=(float)g->ramp+*rf;d=ramp>300?21:(int)(ramp/15.0f);if(!focus)d=-d;rca_gauge_add(g,rst_gauge_delta(d,dt),0);if(g->ramp<INT_MAX&&!rst_tick(&g->ramp,rf,dt))return 0;}}else{if(g->delay>=4){g->ramp=0;*rf=0;}if(g->delay>=30){if(g->gauge>=-9&&g->gauge<=9)g->gauge=0;else{d=rca_extreme_youkai(g)?-5:g->gauge>=g->youkai_tint?-3:g->gauge>0?-2:g->gauge>g->human_tint?2:!rca_extreme_human(g)?3:5;rca_gauge_add(g,rst_gauge_delta(d,dt),0);}}else if(!rst_tick(&g->delay,df,dt))return 0;}return 1;}
#endif

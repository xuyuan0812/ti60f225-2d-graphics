#ifndef REFERENCE_SHARED_TIME_H
#define REFERENCE_SHARED_TIME_H
#include <limits.h>
#include <stdint.h>
#include <math.h>
static inline int rst_rate_valid(float dt){return dt==0||dt==.25f||dt==.5f||dt==1.f/3.f||dt==1;}
static inline int rst_fraction_valid(float f){return isfinite(f)&&f>=0&&f<1;}
static inline int rst_tick_unsigned(unsigned*c,float*f,float dt){if(!c||!f||!rst_rate_valid(dt)||!rst_fraction_valid(*f))return 0;float n=*f;unsigned add=0;if(dt<=.99f){n+=dt;if(n>=1){add=1;n-=1;}}else add=1;if(add&&*c==UINT_MAX)return 0;*c+=add;*f=n;return 1;}
static inline int rst_tick(int*c,float*f,float dt){if(!c||!f||!rst_rate_valid(dt)||!rst_fraction_valid(*f))return 0;float n=*f;int add=0;if(dt<=.99f){n+=dt;if(n>=1){add=1;n-=1;}}else add=1;if(add&&*c==INT_MAX)return 0;*c+=add;*f=n;return 1;}
static inline int rst_decrement(int*c,float*f,float dt){if(!c||!f||!rst_rate_valid(dt)||!rst_fraction_valid(*f))return 0;float n=*f;int sub=0;if(dt<=.99f){n-=dt;if(n<0){sub=1;n+=1;}}else sub=1;if(sub&&*c==INT_MIN)return 0;*c-=sub;*f=n;return 1;}
static inline int rst_gauge_delta(int delta,float dt){return (int)((float)delta*dt);}
static inline int rst_spell_bonus_decay(int progress,int counter,float dt){int amount=(int)((double)((uint32_t)counter/60u)*(double)dt);int64_t next=(int64_t)progress-amount;if(next<INT_MIN||next>INT_MAX)return progress;int v=(int)next;return (int)((int64_t)v-(uint32_t)v%10u);}
static inline float rst_position(float p,float v,float dt){return p+dt*v;}
#endif

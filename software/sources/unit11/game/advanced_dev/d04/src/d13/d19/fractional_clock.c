#include "fractional_clock.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <float.h>
_Static_assert(INT_MAX==2147483647 && FLT_RADIX==2 && FLT_MANT_DIG==24 && sizeof(float)==4,"32-bit int and binary32 required");
static int rate(float dt){return dt==0 || dt==.25f || dt==.5f || dt==1.f/3.f || dt==1;}
static int parts(int *c,float *f,float dt){return c && f && rate(dt) && isfinite(*f) && *f>=0 && *f<1;}
float rfc_value(int c,float f){return (float)c+f;}
int rfc_tick_parts(int *c,float *f,float dt){
 if(!parts(c,f,dt))return 0;
 float n=*f; int64_t v=*c;
 if(dt<=.99f){n+=dt;if(n>=1){v++;n-=1;}}else v++;
 if(v>INT_MAX)return 0;
 *c=(int)v;*f=n;return 1;
}
static int change(int *c,float *f,int amount,float dt,int dec){
 if(!parts(c,f,dt) || amount>16777216 || amount< -16777216)return 0;
 int64_t v=*c;float n=*f;
 if(dt>.99f)v+=dec?-(int64_t)amount:(int64_t)amount;
 else {float delta=(float)amount*dt;n=dec?n-delta:n+delta;float whole=floorf(n);v+=(int64_t)whole;n-=whole;}
 if(v<INT_MIN || v>INT_MAX)return 0;
 *c=(int)v;*f=n;return 1;
}
int rfc_inc_parts(int *c,float *f,int a,float dt){return change(c,f,a,dt,0);}
int rfc_dec_parts(int *c,float *f,int a,float dt){return change(c,f,a,dt,1);}
void rfc_assign(rfc_timer *t,int v){if(t){t->current=v;t->subFrame=0;t->previous=-999;}}
int rfc_tick(rfc_timer *t,float dt){if(!t)return 0;rfc_timer n=*t;n.previous=n.current;if(!rfc_tick_parts(&n.current,&n.subFrame,dt))return 0;*t=n;return 1;}
static int timer_change(rfc_timer *t,int a,float dt,int force,int dec){
 if(!t || (force!=0 && force!=1) || !parts(&t->current,&t->subFrame,dt) || a>16777216 || a< -16777216)return 0;
 rfc_timer n=*t;
 if(force){int64_t v=(int64_t)n.current+(dec?-1:1);if(v<INT_MIN || v>INT_MAX)return 0;n.current=(int)v;n.subFrame=0;n.previous=-999;}
 /* Negative arguments recurse AFTER forced-step handling in original. */
 if(dt<=.99f && a<0){if(!timer_change(&n,-a,dt,force,!dec))return 0;*t=n;return 1;}
 if(dt<=.99f)n.previous=n.current;
 if(!change(&n.current,&n.subFrame,a,dt,dec))return 0;
 *t=n;return 1;
}
int rfc_increment(rfc_timer *t,int a,float dt,int force){return timer_change(t,a,dt,force,0);}
int rfc_decrement(rfc_timer *t,int a,float dt,int force){return timer_change(t,a,dt,force,1);}
int rfc_has_ticked(const rfc_timer *t){return t && t->current!=t->previous;}

/* int32_t can be long even when int and long are both 32-bit (RV32 Newlib).
   Convert values, never pointers; failed operations leave both parts unchanged. */
_Static_assert(INT_MIN==INT32_MIN && INT_MAX==INT32_MAX,"int32 adapter requires equal ranges");
int rfc_tick_parts_i32(int32_t *c,float *f,float dt){
 if(!c || !f)return 0;
 int current=*c;float fraction=*f;
 if(!rfc_tick_parts(&current,&fraction,dt))return 0;
 *c=current;*f=fraction;return 1;
}
int rfc_dec_parts_i32(int32_t *c,float *f,int amount,float dt){
 if(!c || !f)return 0;
 int current=*c;float fraction=*f;
 if(!rfc_dec_parts(&current,&fraction,amount,dt))return 0;
 *c=current;*f=fraction;return 1;
}

#include "homing.h"
#include <math.h>
int campaign_homing_step(float x,float y,float tx,float ty,unsigned age,
                         int active,float *vx,float *vy,float *speed){return campaign_homing_step_timed(x,y,tx,ty,age,1,active,vx,vy,speed);}
int campaign_homing_step_timed(float x,float y,float tx,float ty,unsigned age,int has_ticked,int active,float *vx,float *vy,float *speed){
 if(!vx||!vy||!speed||!isfinite(*speed)||*speed<=0)return 0;
 if(!active)return 1;
 float dx,dy,m;
 if(tx> -100.f&&age<40&&has_ticked){
  dx=tx-x;dy=ty-y;m=sqrtf(dx*dx+dy*dy)/(*speed/4.f);
  if(m<1.f)m=1.f;
  dx=dx/m+*vx;dy=dy/m+*vy;m=sqrtf(dx*dx+dy*dy);
  /* Source division is undefined geometrically for exact cancellation.
     Fail explicitly, never substitute an invented direction. */
  if(m==0.f||!isfinite(m))return 0;
  *speed=m>10.f?10.f:m;if(*speed<1.f)*speed=1.f;
  *vx=dx**speed/m;*vy=dy**speed/m;
 }else if(*speed<10.f){
  *speed+=1.f/3.f;dx=*vx;dy=*vy;m=sqrtf(dx*dx+dy*dy);
  if(m==0.f||!isfinite(m))return 0;
  *vx=dx**speed/m;*vy=dy**speed/m;
 }
 return 1;
}

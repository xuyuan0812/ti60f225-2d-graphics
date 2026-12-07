#include "lastword_laser.h"
#include "lastword_clock.h"
#include <math.h>
#include <limits.h>
static void emit(rl_probe_fn cb,void*ctx,rl_rect*r,int graze,rl_laser*l,float*f){int timer=l->timer,state=(int)l->state;r->graze=graze;if(cb)cb(ctx,r);if(timer!=l->timer||state!=(int)l->state)*f=0;}
int rwl_tick(rl_pool*p,rwl_clock*c,float dt,rl_probe_fn cb,void*ctx){
 if(!p||!c||(dt!=0&&dt!=.25f&&dt!=.5f&&dt!=1.f/3.f&&dt!=1))return 0;
 const unsigned*bound=rl_scan_begin(p);
 for(int i=0;i<(int)*bound;i++)if(p->laser[i].in_use){rl_laser*l=&p->laser[i];if(l->timer==INT_MAX||!isfinite(l->d.end)||!isfinite(l->d.speed)||!isfinite(l->d.start)||!isfinite(l->d.width)||!isfinite(l->d.length)||!isfinite(l->d.end+l->d.speed*dt))return 0;}
 for(int i=0;i<(int)*bound;i++){
  rl_laser*l=&p->laser[i];if(!l->in_use){c->active[i]=0;continue;}if(!c->active[i]||c->state[i]!=(int)l->state||c->timer[i]!=l->timer)c->fraction[i]=0;rl_desc*d=&l->d;
  d->end+=d->speed*dt;if(d->end-d->start>d->length)d->start=d->end-d->length;if(d->start<0)d->start=0;
  rl_rect r={{(d->end-d->start)/2+d->start+d->origin.x,d->origin.y},{(d->end-d->start)*(d->start<=0?1.f:.7f),d->width/2},d->origin,d->angle,0};
  l->draw_width=d->width;
  if(l->state==RL_STARTING){
   if(d->flags&1){int alpha=(int)(rwc_value(l->timer,c->fraction[i])*255/d->startup);l->alpha=(unsigned)(alpha>255?255:alpha);}
   else{int ramp=d->startup>30?30:d->startup;l->draw_width=d->startup-ramp<l->timer?rwc_value(l->timer,c->fraction[i])*d->width/d->startup:1.2f;l->current_width=l->draw_width;r.size.x=l->draw_width/2;}
   if(l->timer>=d->hit_start)emit(cb,ctx,&r,0,l,&c->fraction[i]);
   if(l->timer<d->startup)goto end_tick;
   l->timer=0;c->fraction[i]=0;l->state=RL_ACTIVE;l->current_width=d->width;
  }
  if(l->state==RL_ACTIVE){
   emit(cb,ctx,&r,l->timer%20==0,l,&c->fraction[i]);
   if(l->timer<d->duration)goto end_tick;
   l->timer=0;c->fraction[i]=0;l->state=RL_SHRINKING;
   if(d->shrink==0){l->in_use=0;continue;}
  }
  if(l->state==RL_SHRINKING){
   if(d->flags&1){int alpha=(int)(rwc_value(l->timer,c->fraction[i])*255/d->startup);l->alpha=(unsigned)(alpha>255?255:alpha);}
   else if(d->shrink>0){l->draw_width=d->width-rwc_value(l->timer,c->fraction[i])*d->width/d->shrink;r.size.x=l->draw_width/2;}
   if(l->timer<d->hit_end)emit(cb,ctx,&r,0,l,&c->fraction[i]);
   if(l->timer>=d->shrink){l->in_use=0;continue;}
  }
 end_tick:
  if(d->start>=640)l->in_use=0;
  if(!rwc_tick_parts(&l->timer,&c->fraction[i],dt))return 0;c->active[i]=l->in_use;c->state[i]=l->state;c->timer[i]=l->timer;
 }
 /* Empty tail still clears the fractional clock's active flags exactly. */
 for(unsigned i=*bound;i<RL_CAPACITY;i++)c->active[i]=0;
 if(p->suppression)p->suppression--;return 1;
}

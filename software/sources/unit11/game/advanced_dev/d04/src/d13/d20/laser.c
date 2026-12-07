#include "laser.h"
#include "../engine/math_pair.h"
#include <math.h>
#include <string.h>
#include <float.h>
_Static_assert(FLT_RADIX==2 && FLT_MANT_DIG==24 && sizeof(float)==4,"binary32 required");
static int finite_bound(float x){
 union {float f;uint32_t word;} value={.f=x};
 return (value.word&UINT32_C(0x7fffffff))<=UINT32_C(0x49742400);
}
static int valid(const rl_desc*d){
 return d && finite_bound(d->origin.x)&&finite_bound(d->origin.y)&&finite_bound(d->angle)&&finite_bound(d->speed)&&finite_bound(d->start)&&finite_bound(d->end)&&finite_bound(d->length)&&finite_bound(d->width)&&d->length>=0&&d->width>=0&&d->startup>=0&&d->startup<=1000000&&d->duration>=0&&d->duration<=1000000&&d->shrink>=0&&d->shrink<=1000000&&d->hit_start>=0&&d->hit_end>=0&&(!(d->flags&1)||d->startup>0);
}
/* Indices are private performance hints, never serialized in rl_pool. */
typedef struct {rl_pool*pool;unsigned limit;} rl_native_index;
static rl_native_index rl_indices[4];
static const unsigned rl_full_bound=RL_CAPACITY;
static rl_native_index*rl_find_index(const rl_pool*p){
 for(unsigned i=0;i<4;i++)if(rl_indices[i].pool==p)return &rl_indices[i];return NULL;
}
int rl_index_enable(rl_pool*p){
 if(!p)return 0;rl_native_index*index=rl_find_index(p);
 if(!index)for(unsigned i=0;i<4;i++)if(!rl_indices[i].pool){index=&rl_indices[i];break;}
 if(!index)return 0;
 unsigned limit=RL_CAPACITY;while(limit&&!p->laser[limit-1].in_use)--limit;
 index->limit=limit;index->pool=p;return 1;
}
void rl_index_forget(rl_pool*p){
 rl_native_index*index=rl_find_index(p);if(index){index->limit=RL_CAPACITY;index->pool=NULL;}
}
const unsigned*rl_scan_begin(rl_pool*p){
 rl_native_index*index=rl_find_index(p);if(!index)return &rl_full_bound;
 while(index->limit&&!p->laser[index->limit-1].in_use)--index->limit;
 return &index->limit;
}
void rl_init(rl_pool*p){rl_index_forget(p);memset(p,0,sizeof(*p));}
void rl_slots_init(rl_slots*s){s->selected=0;for(int i=0;i<RL_SLOTS;i++)s->slot[i]=-1;}
rl_result rl_spawn(rl_pool*p,const rl_desc*d,rl_vec player,int*out){
 if(!p||!out||!valid(d)||!finite_bound(player.x)||!finite_bound(player.y))return RL_INVALID;
 if(p->suppression && !(d->flags&4)){*out=0;return RL_SUPPRESSED;}
 for(int i=0;i<RL_CAPACITY;i++)if(!p->laser[i].in_use){
  rl_laser*l=&p->laser[i]; /* current_width deliberately retained on reuse: spawn does not assign it. */
  l->d=*d;if(d->aimed)l->d.angle+=atan2f(player.y-d->origin.y,player.x-d->origin.x);
  l->in_use=1;l->timer=0;l->state=d->startup?RL_STARTING:RL_ACTIVE;l->hide_cap=0;l->alpha=255;l->draw_width=d->width;rl_native_index*index=rl_find_index(p);if(index&&index->limit<(unsigned)i+1)index->limit=(unsigned)i+1;*out=i;return RL_OK;
 }
 *out=-1;return RL_FULL; /* Source returns one-past array; never expose invalid pointer. */
}
rl_result rl_create(rl_pool*p,rl_slots*s,const rl_desc*d,rl_vec player){
 if(!s||s->selected<0||s->selected>=RL_SLOTS)return RL_INVALID;
 int index=-1;rl_result r=rl_spawn(p,d,player,&index);
 if(r!=RL_INVALID)s->slot[s->selected]=index;
 return r;
}
static void emit(rl_probe_fn cb,void*ctx,rl_rect*r,int graze){r->graze=graze;if(cb)cb(ctx,r);}
void rl_tick(rl_pool*p,rl_probe_fn cb,void*ctx){
 const unsigned*bound=rl_scan_begin(p);
 for(int i=0;i<(int)*bound;i++){
  rl_laser*l=&p->laser[i];if(!l->in_use)continue;rl_desc*d=&l->d;
  d->end+=d->speed;if(d->end-d->start>d->length)d->start=d->end-d->length;if(d->start<0)d->start=0;
  rl_rect r={{(d->end-d->start)/2+d->start+d->origin.x,d->origin.y},{(d->end-d->start)*(d->start<=0?1.f:.7f),d->width/2},d->origin,d->angle,0};
  l->draw_width=d->width;
  if(l->state==RL_STARTING){
   if(d->flags&1){int alpha=(int)((float)l->timer*255/d->startup);l->alpha=(unsigned)(alpha>255?255:alpha);}
   else{int ramp=d->startup>30?30:d->startup;l->draw_width=d->startup-ramp<l->timer?(float)l->timer*d->width/d->startup:1.2f;l->current_width=l->draw_width;r.size.x=l->draw_width/2;}
   if(l->timer>=d->hit_start)emit(cb,ctx,&r,0);
   if(l->timer<d->startup)goto end_tick;
   l->timer=0;l->state=RL_ACTIVE;l->current_width=d->width;
  }
  if(l->state==RL_ACTIVE){
   emit(cb,ctx,&r,l->timer%20==0);
   if(l->timer<d->duration)goto end_tick;
   l->timer=0;l->state=RL_SHRINKING;
   if(d->shrink==0){l->in_use=0;continue;}
  }
  if(l->state==RL_SHRINKING){
   if(d->flags&1){int alpha=(int)((float)l->timer*255/d->startup);l->alpha=(unsigned)(alpha>255?255:alpha);}
   else if(d->shrink>0){l->draw_width=d->width-(float)l->timer*d->width/d->shrink;r.size.x=l->draw_width/2;}
   if(l->timer<d->hit_end)emit(cb,ctx,&r,0);
   if(l->timer>=d->shrink){l->in_use=0;continue;}
  }
 end_tick:
  if(d->start>=640)l->in_use=0;
  l->timer++;
 }
 if(p->suppression)p->suppression--;
}
static int overlaps(float px,float py,rl_vec half,const rl_rect*r,float expand){
 return !(px-half.x>r->center.x+r->size.x/2+expand || px+half.x<r->center.x-r->size.x/2-expand || py-half.y>r->center.y+r->size.y/2+expand || py+half.y<r->center.y-r->size.y/2-expand);
}
rl_contact rl_collide(const rl_rect*r,const rl_player*p){
 rl_contact c={0,0,0};float x=p->pos.x-r->origin.x,y=p->pos.y-r->origin.y,co,si;campaign_sincos_pair(r->angle,&co,&si);
 float px=x*co+y*si+r->origin.x,py=-x*si+y*co+r->origin.y;
 if(overlaps(px,py,p->half,r,0)){c.replay_hit=1;c.hit=p->state==RL_PLAYER_ALIVE;return c;}
 if(r->graze && p->state!=RL_PLAYER_DYING && p->state!=RL_PLAYER_SPAWNING && overlaps(px,py,p->half,r,48))c.graze=1;
 return c;
}
void rl_cancel(rl_laser*l){if(l->in_use&&l->state<RL_SHRINKING){l->state=RL_SHRINKING;l->timer=0;l->d.width=l->current_width;}}
void rl_clear(rl_pool*p,int mode,int award,rl_item_fn cb,void*ctx){
 for(int i=0;i<RL_CAPACITY;i++){rl_laser*l=&p->laser[i];if(!l->in_use||((l->d.flags&4)&&mode!=4))continue;
  if(l->state<RL_SHRINKING){rl_cancel(l);if(award&&mode!=4&&cb)for(float r=l->d.start;r<l->d.end;r+=32.f){rl_vec v={l->d.origin.x+cosf(l->d.angle)*r,l->d.origin.y+sinf(l->d.angle)*r};cb(ctx,v);}}
  l->d.hit_end=0;
 }
 p->suppression=10;
}
void rl_despawn(rl_pool*p,int award,rl_item_fn cb,void*ctx){
 for(int i=0;i<RL_CAPACITY;i++){rl_laser*l=&p->laser[i];if(!l->in_use)continue;
  if(l->state<RL_SHRINKING){rl_cancel(l);if(award&&cb){cb(ctx,l->d.origin);for(float r=l->d.start;r<l->d.end;r+=32.f){rl_vec v={l->d.origin.x+cosf(l->d.angle)*r,l->d.origin.y+sinf(l->d.angle)*r};cb(ctx,v);}}}
  l->d.hit_end=0;
 }
 p->suppression=10;
}
static float wrap(float a){const float pi=3.14159265358979323846f;while(a>pi)a-=2*pi;while(a< -pi)a+=2*pi;return a;}
int rl_command(rl_pool*p,rl_slots*s,int op,int slot,float a,float b,rl_vec world,rl_vec player){
 if(op==154){for(int i=0;i<RL_SLOTS;i++)s->slot[i]=-1;return 0;}
 if(slot<0||slot>=RL_SLOTS)return -1;
 if(op==116){s->selected=slot;return 0;}
 if(!finite_bound(a)||!finite_bound(b)||!finite_bound(world.x)||!finite_bound(world.y)||!finite_bound(player.x)||!finite_bound(player.y))return -1;
 int index=s->slot[slot];if(index==-1)return 0;if(index<0||index>=RL_CAPACITY)return -1;rl_laser*l=&p->laser[index];
 switch(op){case 117:l->d.angle=wrap(l->d.angle+a);break;case 118:l->d.angle=atan2f(player.y-l->d.origin.y,player.x-l->d.origin.x)+a;break;case 119:l->d.origin=(rl_vec){world.x+a,world.y+b};break;case 120:return l->in_use!=0;case 121:rl_cancel(l);break;case 167:l->d.angle=a;break;case 170:l->hide_cap=(uint8_t)(int)a;break;case 171:if(a<0)return -1;l->d.length=a;break;case 172:l->d.start=a;l->d.end=b;break;default:return -1;}return 0;
}
void rl_ex_rotating(int v,rl_vec origin,float angle,int periodic12,rl_probe_fn cb,void*ctx){
 static const float outer[]={160,240,288},inner[]={128,192,224};if(v<0||v>2)return;
 rl_rect r={{origin.x+295,origin.y},{590,inner[v]},origin,angle,1};
 if(periodic12)emit(cb,ctx,&r,1);
 r.size.y=outer[v];emit(cb,ctx,&r,0);
}
void rl_endpoints(const rl_laser*l,rl_vec*a,rl_vec*b){float c,s;campaign_sincos_pair(l->d.angle,&c,&s);*a=(rl_vec){l->d.origin.x+c*l->d.start,l->d.origin.y+s*l->d.start};*b=(rl_vec){l->d.origin.x+c*l->d.end,l->d.origin.y+s*l->d.end};}

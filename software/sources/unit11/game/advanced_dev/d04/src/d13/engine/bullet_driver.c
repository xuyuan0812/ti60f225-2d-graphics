#include "bullet_driver.h"
#include "quiet_transform.h"
#include <math.h>
#include <string.h>
#include <limits.h>
#include <float.h>
#include <stddef.h>
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24
#error Binary32 required
#endif
#define PI 3.14159265358979323846f
void campaign_bullet_set_noop_sound(rb_sound fn){rb_set_noop_sound(fn);}
void campaign_bullet_index_enable(rbt2_pool*p){rb_index_enable(p?&p->base:NULL);}
void campaign_bullet_index_forget(rbt2_pool*p){if(p)rb_index_forget(&p->base);}
unsigned campaign_bullet_index_state(const rb_pool*p,unsigned i){return rb_index_state(p,i);}
void campaign_bullet_index_capture(const rb_pool*p,uint32_t out[RB_CAPACITY/32]){rb_index_capture(p,out);}
unsigned campaign_bullet_index_next(const rb_pool*p,unsigned start){return rb_index_next(p,start);}
static unsigned previous_slot(const rb_pool*p,unsigned before){return rb_index_previous(p,before);}
#define ACTIVE_IMPLEMENTED (1u|16u|32u|64u|0x20000u)
#define IMPLEMENTED (ACTIVE_IMPLEMENTED|RBT2_SET_CULL_DELAY|RBT2_SET_SPRITE|RBT2_PLAY_SOUND)
#include "../d12/sprite_metrics.inc"
static int finite_b(const rb_bullet*b){return isfinite(b->angle)&&isfinite(b->speed)&&isfinite(b->velocity.x)&&isfinite(b->velocity.y)&&isfinite(b->position.x)&&isfinite(b->position.y);}
/* No transform record runs in this case. Validate the same final bullet
 * before committing only its two changed coordinates and cull delay. The
 * visit and age operations remain with each original driver. */
int campaign_bullet_try_inert(rb_pool*p,unsigned i,rbt_state*s,int*delay,int freeze,rb_status*out){
 rb_bullet *b=&p->bullets[i];
 if(b->state!=1||s->active||s->index>18||!rb_sound_is_noop(p->sound)||
    (s->index<18&&s->program.records[s->index].kind))return 0;
 *out=RB_BAD_INPUT;
 if(b->age==UINT32_MAX||*delay==INT_MIN||!finite_b(b))return 1;
 rb_vec position=b->position;
 if(!freeze){position.x+=b->velocity.x;position.y+=b->velocity.y;}
 if(!isfinite(position.x)||!isfinite(position.y))return 1;
 b->position=position;if(*delay)--*delay;*out=RB_OK;return 1;
}
static rb_vec vec(float a,float m){return rb_vector_exact(a,m);}
static float norm_add(float a,float b){int i=0;a+=b;while(a>PI){a-=2.0f*PI;if(i++>16)break;}while(a< -PI){a+=2.0f*PI;if(i++>16)break;}return a;}
void rbt2_init(rbt2_pool*p){if(p){rb_index_forget(&p->base);memset(p,0,sizeof(*p));}}
rb_status rbt2_validate(const rb_descriptor*d,const rbt_program*p){
 unsigned i;if(!d||!p||p->start_index>18)return RB_BAD_INPUT;
 if(d->program!=0||d->flags&~(IMPLEMENTED|14u|512u))return RB_UNSUPPORTED;
 for(i=0;i<18;i++){const rbt_record*r=&p->records[i];
  if(r->kind!=0&&r->kind!=1&&r->kind!=16&&r->kind!=32&&r->kind!=64&&r->kind!=0x20000&&r->kind!=RBT2_SET_CULL_DELAY&&r->kind!=RBT2_SET_SPRITE&&r->kind!=RBT2_PLAY_SOUND)return RB_UNSUPPORTED;
  if(!isfinite(r->a)||!isfinite(r->b)||r->duration==INT_MAX)return RB_BAD_INPUT;
  if(r->kind==RBT2_SET_SPRITE){rbt2_metrics m;if(!rbt2_sprite_metrics(r->duration,r->repeat,&m))return RB_BAD_INPUT;}
  if(r->kind==RBT2_PLAY_SOUND&&r->duration<0)return RB_BAD_INPUT;
  if(r->kind==RBT2_SET_CULL_DELAY&&r->duration==INT_MIN)return RB_BAD_INPUT;
 }return RB_OK;
}
static void sound(rbt2_pool*p,const rbt_program*program){if(program->transform_sound>=0)p->base.sound(p->base.context,program->transform_sound,0.0f);}
static void advance(rbt2_pool*p,rb_bullet*b,rbt_state*s,rbt2_extra*x,float mult,const rbt_program*program,uint32_t*selected){
 while(s->index<18){rbt_record r=program->records[s->index];
  if(!r.kind||(!r.allow_while_active&&s->active))return;
  if(!(b->flags&r.kind)){s->index++;continue;}
  /* These three records are immediate and tail-dispatch the following record.
     They never enter activeTransformFlags, so they cannot act as a WAIT. */
  if(r.kind==RBT2_SET_CULL_DELAY){x->cull_delay=r.duration;s->index++;continue;}
  if(r.kind==RBT2_SET_SPRITE){b->type=r.duration;b->color=r.repeat;x->sprite_generation++;s->index++;continue;}
  if(r.kind==RBT2_PLAY_SOUND){p->base.sound(p->base.context,r.duration,b->position.x);s->index++;continue;}
  if(selected)*selected=r.kind;
  s->active|=r.kind;
  switch(r.kind){
   case 1:s->decel_timer=0;break;
   case 16:s->vector=r;s->vector_timer=0;s->acceleration=vec(r.b> -990.0f?r.b:b->angle,mult*r.a);if(s->index)sound(p,program);break;
   case 32:s->polar=r;s->polar_timer=0;if(s->index)sound(p,program);break;
   case 64:s->direction=r;if(r.b<= -999.0f)s->direction.b=b->speed;s->direction_timer=0;s->completed=0;break;
   case 0x20000:s->wait_timer=r.duration;break;
  }s->index++;return;
 }
}
static unsigned next_new_slot(const rb_pool*p,const uint32_t used[RB_CAPACITY/32],unsigned start,unsigned limit){return rb_index_new_next(p,used,start,limit);}
static void install_program(rbt2_pool*p,unsigned i,const rb_descriptor*d,const rbt_program*g,float mult){
 rb_bullet*b=&p->base.bullets[i];rbt_state*s=&p->transforms[i];rbt2_extra*x=&p->extra[i];uint16_t offscreen=x->offscreen_frames;uintptr_t source=(uintptr_t)(const void*)g,owner=(uintptr_t)(void*)p;
 int external=source>=owner?source-owner>=sizeof(*p):owner-source>=sizeof(*g);
 if(external)memset((char*)s+offsetof(rbt_state,index),0,sizeof(*s)-offsetof(rbt_state,index));
 else memset(s,0,sizeof(*s));
 memset(x,0,sizeof(*x));x->offscreen_frames=offscreen;x->spawn_type=d->type;x->spawn_color=d->color;s->program=*g;s->index=g->start_index;b->flags=d->flags;rb_index_mark(&p->base,i);advance(p,b,s,x,mult,&s->program,NULL);
}
rb_status rbt2_emit(rbt2_pool*p,const rb_descriptor*d,const rbt_program*g,rb_vec o,rb_vec target,float mult){
 unsigned i,k,start;uint32_t used[RB_CAPACITY/32];rb_descriptor basic;rb_status e;
 if(!p)return RB_BAD_INPUT;
 e=rbt2_validate(d,g);if(e)return p->base.error=e;
 if((g->transform_sound>=0||(d->flags&512))&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
 /* Preflight enabled positioned sounds, including those reached only later. */
 for(i=g->start_index;i<18;i++)if(g->records[i].kind==RBT2_PLAY_SOUND&&(d->flags&RBT2_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
 campaign_bullet_index_capture(&p->base,used);
 start=p->base.cursor;basic=*d;basic.flags&=0x0fu;basic.program=0;
 e=rb_emit(&p->base,&basic,o,target,mult);
 /* rb_emit can partially fill on capacity exhaustion. Install programs for each emitted slot even then. */
 if(rb_index_managed(&p->base)&&start<RB_CAPACITY){
  /* Same cyclic ascending source order. Re-read live bits after each host
     callback so newly emitted future slots still receive this program. */
  for(unsigned pass=0;pass<2;pass++){
   unsigned lo=pass?0:start,hi=pass?start:RB_CAPACITY;
   for(i=next_new_slot(&p->base,used,lo,hi);i<hi;i=next_new_slot(&p->base,used,i+1,hi))
    install_program(p,i,d,g,mult);
  }
 }else for(k=0;k<RB_CAPACITY;k++){
  i=(start+k)%RB_CAPACITY;
  if(!(used[i>>5]&(UINT32_C(1)<<(i&31)))&&p->base.bullets[i].state)install_program(p,i,d,g,mult);
 }

 if((d->flags&512)&&(e==RB_OK||e==RB_POOL_CLIPPED))p->base.sound(p->base.context,d->spawn_sound,o.x);
 return p->base.error=e;
}
static rb_status update(rbt2_pool*p,rb_bullet*b,rbt_state*s,rbt2_extra*x,float m,const rbt_program*program,uint32_t*selected){
 float mag;advance(p,b,s,x,m,program,selected);
 if(s->active&1){if(s->decel_timer<=16){mag=5.0f-(float)s->decel_timer*5.0f/16.0f;b->velocity=vec(b->angle,(mag+b->speed)*m);}else s->active&=~1u;s->decel_timer++;}
 if(s->active&16){if(s->vector_timer>=s->vector.duration)s->active&=~16u;else{b->velocity.x+=s->acceleration.x*m;b->velocity.y+=s->acceleration.y*m;if(fabsf(b->velocity.x)>0.0001f||fabsf(b->velocity.y)>0.0001f)b->angle=atan2f(b->velocity.y,b->velocity.x);}s->vector_timer++;}
 if(s->active&32){if(s->polar_timer>=s->polar.duration)s->active&=~32u;else{b->angle=norm_add(b->angle,m*s->polar.b);b->speed+=m*s->polar.a;b->velocity=vec(b->angle,m*b->speed);}s->polar_timer++;}
 if(s->active&64){if(s->direction_timer>=s->direction.duration){sound(p,program);s->completed++;if(s->completed>=s->direction.repeat)s->active&=~64u;b->angle+=s->direction.a;b->speed=s->direction.b;mag=b->speed;s->direction_timer=0;}else{mag=b->speed-((float)s->direction_timer*b->speed)/(float)s->direction.duration;}b->velocity=vec(b->angle,mag*m);s->direction_timer++;}
 if(s->active&0x20000){if(s->wait_timer<=0)s->active&=~0x20000u;else s->wait_timer--;}
 return finite_b(b)?RB_OK:RB_BAD_INPUT;
}
/* Predict only callback reachability; the real update still performs every
   original arithmetic operation, record write and timer change. */
static int update_calls_host(const rb_bullet*b,const rbt_state*s,rb_sound host_sound,rb_spawn_done host_spawn){
 if(b->state==5)return 0;
 if(s->index>18)return 1;
 if(b->state>1&&b->state<5&&rb_sound_is_noop(host_sound)&&rb_spawn_is_readonly(host_spawn))return 0;
 if(b->state!=1)return 1;
 if(rb_sound_is_noop(host_sound))return 0;
 int audible=s->program.transform_sound>=0;
 if(audible&&(s->active&64u)&&s->direction_timer>=s->direction.duration)return 1;
 for(unsigned index=s->index;index<18;index++){
  const rbt_record*r=&s->program.records[index];
  if(!r->kind||(!r->allow_while_active&&s->active))return 0;
  if(!(b->flags&r->kind))continue;
  if(r->kind==RBT2_PLAY_SOUND)return 1;
  if(r->kind==RBT2_SET_CULL_DELAY||r->kind==RBT2_SET_SPRITE)continue;
  if(audible&&index&&(r->kind==16||r->kind==32))return 1;
  if(audible&&r->kind==64&&r->duration<=0)return 1;
  return 0;
 }
 return 0;
}
rb_status campaign_bullet_step(rbt2_pool*p,float m,int freeze,CampaignBulletVisit visit,void*ctx){
 unsigned i,count=0;if(!p||!isfinite(m)||m<=0)return RB_BAD_INPUT;
 /* Original OnUpdate: slot 0, then 1535 down through 1. */
 for(i=0;i<RB_CAPACITY;i=i?previous_slot(&p->base,i):previous_slot(&p->base,RB_CAPACITY)){
  /* Empty slots have no observable update. Test before copying the 552-byte
   * transform state; most slots are empty during normal play. */
  if(!campaign_bullet_index_state(&p->base,i))continue;
  rb_status inert_status;
  if(campaign_bullet_try_inert(&p->base,i,&p->transforms[i],&p->extra[i].cull_delay,freeze,&inert_status)){
   ++count;if(inert_status)return p->base.error=inert_status;
   if(visit&&!visit(ctx,i))return p->base.error=RB_NEEDS_HOST;
   if(p->base.bullets[i].state)p->base.bullets[i].age++;
   continue;
  }
  rb_bullet b=p->base.bullets[i];rbt_state s;rbt2_extra x;rb_status e;uint32_t selected=0;count++;
  const rbt_state *source=&p->transforms[i];
  /* Retain complete local snapshots wherever a host callback can observe
     or mutate the pool before commit. Otherwise its program and inactive
     transform records remain in place; only timers and actual writes move. */
  int despawning=b.state==5;
  int quiet=!update_calls_host(&b,source,p->base.sound,p->base.spawn_done);
  if(quiet){
   if(despawning){s.index=source->index;s.active=source->active;}
   else{
   const size_t begin=offsetof(rbt_state,index),end=offsetof(rbt_state,vector);
   memcpy((char*)&s+begin,(const char*)source+begin,end-begin);
   if(s.active&16u){s.vector=source->vector;s.acceleration=source->acceleration;}
   if(s.active&32u)s.polar=source->polar;
   if(s.active&64u)s.direction=source->direction;
   }
   x.cull_delay=p->extra[i].cull_delay;x.sprite_generation=p->extra[i].sprite_generation;
  }else{s=*source;x=p->extra[i];}
  const rbt_program *program=quiet?&source->program:&s.program;
  if(b.state>5||s.index>18||s.active&~ACTIVE_IMPLEMENTED||b.age==UINT32_MAX||x.cull_delay==INT_MIN)return p->base.error=RB_BAD_INPUT;
  if(program->transform_sound>=0&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if((b.flags&RBT2_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if(b.state>1&&b.state<5){int done;float div=b.state==2?2.0f:b.state==3?2.5f:3.0f;b.position.x+=b.velocity.x/div;b.position.y+=b.velocity.y/div;
   if(!p->base.spawn_done)return p->base.error=RB_NEEDS_HOST;
   done=p->base.spawn_done(p->base.context,i,&b);if(done<0)return p->base.error=RB_NEEDS_HOST;b.spawn_ticks++;if(done)b.state=1;
  }
  if(b.state==5&&!freeze){b.position.x+=b.velocity.x/2;b.position.y+=b.velocity.y/2;}
  if(b.state==1){e=update(p,&b,&s,&x,m,program,&selected);if(e)return p->base.error=e;if(x.cull_delay!=0)x.cull_delay--;if(!freeze){b.position.x+=b.velocity.x;b.position.y+=b.velocity.y;}}
  if(!finite_b(&b)||b.age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;
  if(despawning){rbt_store_changed(&p->base.bullets[i].position,&b.position,sizeof b.position);}
   else if(quiet){
    rbt_store_changed(&p->base.bullets[i],&b,sizeof b);
    rbt_quiet_store(&p->transforms[i],&s,selected);
    if(p->extra[i].cull_delay!=x.cull_delay)p->extra[i].cull_delay=x.cull_delay;
    if(p->extra[i].sprite_generation!=x.sprite_generation)p->extra[i].sprite_generation=x.sprite_generation;
  }else{
   p->base.bullets[i]=b;p->transforms[i]=s;p->extra[i]=x;
   /* A callback may have released this slot. The original local snapshot
      reactivates it on commit; its managed index must reflect that too. */
   rb_index_mark(&p->base,i);
  }
  if(visit&&!visit(ctx,i))return p->base.error=RB_NEEDS_HOST;
  if(p->base.bullets[i].state)p->base.bullets[i].age++;
 }p->base.active_count_snapshot=count;return p->base.error=RB_OK;
}
void rbt2_release(rbt2_pool*p,unsigned i){if(p&&i<RB_CAPACITY){uint16_t n=p->extra[i].offscreen_frames;rb_release(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));p->extra[i].offscreen_frames=n;}}
void rbt2_clear_all_slots(rbt2_pool*p){
 if(!p)return;rb_clear_all_slots(&p->base);
 memset(p->transforms,0,sizeof p->transforms);memset(p->extra,0,sizeof p->extra);
}
void rbt2_clear_slot(rbt2_pool*p,unsigned i){if(p&&i<RB_CAPACITY){memset(&p->base.bullets[i],0,sizeof(p->base.bullets[i]));rb_index_mark(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));}}
int rbt2_inside_playfield(const rb_bullet*b,float w,float h){
 if(!b||!isfinite(b->position.x)||!isfinite(b->position.y)||!isfinite(w)||!isfinite(h)||w<=0||h<=0)return -1;
 return !(w/2.0f+b->position.x<0.0f||b->position.x-w/2.0f>384.0f||h/2.0f+b->position.y<0.0f||b->position.y-h/2.0f>448.0f);
}
int rbt2_sprite_metrics(int type,int color,rbt2_metrics*out){
 rbt2_metrics m;
 if(!out||type<0||type>=21||color<0||color>=16||!sprite_dimensions[type][color][0])return 0;
 m.width=sprite_dimensions[type][color][0];m.height=sprite_dimensions[type][color][1];
 m.collision_x=m.collision_y=template_collision[type];m.draw_bucket=template_bucket[type];*out=m;return 1;
}
int rbt2_should_cull(rbt2_pool*p,unsigned i,int inside){
 rb_bullet*b;rbt2_extra*x;
 if(!p||i>=RB_CAPACITY||(inside!=0&&inside!=1))return -1;
 b=&p->base.bullets[i];x=&p->extra[i];
 if(!b->state||b->state>1)return 0;
 if(x->cull_checked&&x->last_cull_age==b->age)return x->cull_result;
 x->last_cull_age=b->age;x->cull_checked=1;x->cull_result=0;
 if(x->cull_delay!=0)return 0;
 if(inside)x->offscreen_frames=0;
 else if(p->transforms[i].active&64){
  x->offscreen_frames=(uint16_t)(x->offscreen_frames+1u);
  if(x->offscreen_frames>=128)x->cull_result=1;
 }else if(!x->offscreen_frames)x->cull_result=1;
 else x->offscreen_frames--;
 return x->cull_result;
}

rb_status rbt2_step(rbt2_pool*p,float m,int freeze){return campaign_bullet_step(p,m,freeze,0,0);}

#include "stage5_transforms.h"
#include <math.h>
#include <string.h>
#include <stddef.h>
#include "../engine/quiet_transform.h"
#include <limits.h>
#include <float.h>
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24
#error Binary32 required
#endif
#define PI 3.14159265358979323846f
#define ACTIVE_IMPLEMENTED (1u|16u|32u|64u|128u|2048u|0x400000u|0x800000u|0x20000u)
#define IMPLEMENTED (ACTIVE_IMPLEMENTED|R5BT_SET_CULL_DELAY|R5BT_SET_SPRITE|R5BT_PLAY_SOUND)
#include "../d12/sprite_metrics.inc"
static int finite_b(const rb_bullet*b){return isfinite(b->angle)&&isfinite(b->speed)&&isfinite(b->velocity.x)&&isfinite(b->velocity.y)&&isfinite(b->position.x)&&isfinite(b->position.y);}
static rb_vec vec(float a,float m){return rb_vector_exact(a,m);}
static float norm_add(float a,float b){int i=0;a+=b;while(a>PI){a-=2.0f*PI;if(i++>16)break;}while(a< -PI){a+=2.0f*PI;if(i++>16)break;}return a;}
void r5bt_init(r5bt_pool*p){if(p){rb_index_forget(&p->base);memset(p,0,sizeof(*p));}}
rb_status r5bt_validate(const rb_descriptor*d,const rbt_program*p){
 unsigned i;if(!d||!p||p->start_index>18)return RB_BAD_INPUT;
 if(d->program!=0||d->flags&~(IMPLEMENTED|14u|512u|4096u|0x100000u|0x200000u))return RB_UNSUPPORTED;
 for(i=0;i<18;i++){const rbt_record*r=&p->records[i];
  if(r->kind!=0&&r->kind!=1&&r->kind!=16&&r->kind!=32&&r->kind!=64&&r->kind!=128&&r->kind!=2048&&r->kind!=0x400000&&r->kind!=0x800000&&r->kind!=0x20000&&r->kind!=R5BT_SET_CULL_DELAY&&r->kind!=R5BT_SET_SPRITE&&r->kind!=R5BT_PLAY_SOUND)return RB_UNSUPPORTED;
  if(!isfinite(r->a)||!isfinite(r->b)||r->duration==INT_MAX)return RB_BAD_INPUT;
  if(r->kind==R5BT_SET_SPRITE){r5bt_metrics m;if(!r5bt_sprite_metrics(r->duration,r->repeat,&m))return RB_BAD_INPUT;}
  if(r->kind==R5BT_PLAY_SOUND&&r->duration<0)return RB_BAD_INPUT;
  if(r->kind==R5BT_SET_CULL_DELAY&&r->duration==INT_MIN)return RB_BAD_INPUT;
 }return RB_OK;
}
static void sound(r5bt_pool*p,const rbt_program*program){if(program->transform_sound>=0)p->base.sound(p->base.context,program->transform_sound,0.0f);}
static void advance(r5bt_pool*p,rb_bullet*b,rbt_state*s,r5bt_extra*x,float mult,const rbt_program*program,uint32_t*selected){
 while(s->index<18){rbt_record r=program->records[s->index];
  if(!r.kind||(!r.allow_while_active&&s->active))return;
  if(!(b->flags&r.kind)){s->index++;continue;}
  /* These three records are immediate and tail-dispatch the following record.
     They never enter activeTransformFlags, so they cannot act as a WAIT. */
  if(r.kind==R5BT_SET_CULL_DELAY){x->cull_delay=r.duration;s->index++;continue;}
  if(r.kind==R5BT_SET_SPRITE){b->type=r.duration;b->color=r.repeat;x->vm_type=1;x->additive=0;x->alpha=255;x->sprite_offset=0;x->alpha_timer=0;x->sprite_generation++;s->index++;continue;}
  if(r.kind==R5BT_PLAY_SOUND){p->base.sound(p->base.context,r.duration,b->position.x);s->index++;continue;}
  if(selected)*selected=r.kind;
  s->active|=r.kind;
  switch(r.kind){
   case 1:s->decel_timer=0;break;
   case 16:s->vector=r;s->vector_timer=0;s->acceleration=vec(r.b> -990.0f?r.b:b->angle,mult*r.a);if(s->index)sound(p,program);break;
   case 32:s->polar=r;s->polar_timer=0;if(s->index)sound(p,program);break;
   case 64:case 128:s->direction=r;if(r.b<= -999.0f)s->direction.b=b->speed;s->direction_timer=0;s->completed=0;break;
   case 2048:x->bounce_speed=r.a>=0?r.a:b->speed;x->bounce_limit=r.duration;x->bounces=0;break;
   case 0x400000:case 0x800000:x->wrap_timer=r.duration;break;
 case 0x20000:s->wait_timer=r.duration;break;
  }s->index++;return;
 }
}
static void install_emitted_program(r5bt_pool*p,unsigned i,const rb_descriptor*d,const rbt_program*g,float mult){
 rb_bullet*b=&p->base.bullets[i];rbt_state*s=&p->transforms[i];r5bt_extra*x=&p->extra[i];uint16_t offscreen=x->offscreen_frames;memset(s,0,sizeof(*s));memset(x,0,sizeof(*x));x->offscreen_frames=offscreen;x->vm_type=1;x->alpha=255;x->spawn_type=d->type;x->spawn_color=d->color;s->program=*g;s->index=g->start_index;b->flags=d->flags;advance(p,b,s,x,mult,&s->program,NULL);
}
rb_status r5bt_emit(r5bt_pool*p,const rb_descriptor*d,const rbt_program*g,rb_vec o,rb_vec target,float mult){
 unsigned i,k,start;uint32_t used[RB_CAPACITY/32];rb_descriptor basic;rb_status e;
 if(!p)return RB_BAD_INPUT;
 e=r5bt_validate(d,g);if(e)return p->base.error=e;
 if((g->transform_sound>=0||(d->flags&512))&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
 /* Preflight enabled positioned sounds, including those reached only later. */
 for(i=g->start_index;i<18;i++)if(g->records[i].kind==R5BT_PLAY_SOUND&&(d->flags&R5BT_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
 rb_index_capture(&p->base,used);
 start=p->base.cursor;basic=*d;basic.flags&=0x0fu;basic.program=0;
 e=rb_emit(&p->base,&basic,o,target,mult);
 /* rb_emit can partially fill on capacity exhaustion. Install programs for each emitted slot even then. */
 if(rb_index_managed(&p->base)&&start<RB_CAPACITY){
  for(unsigned pass=0;pass<2;pass++){
   unsigned lo=pass?0:start,hi=pass?start:RB_CAPACITY;
   for(i=rb_index_new_next(&p->base,used,lo,hi);i<hi;i=rb_index_new_next(&p->base,used,i+1,hi))
    install_emitted_program(p,i,d,g,mult);
  }
 }else for(k=0;k<RB_CAPACITY;k++){
  i=(start+k)%RB_CAPACITY;
  if(!(used[i>>5]&(UINT32_C(1)<<(i&31)))&&p->base.bullets[i].state)install_emitted_program(p,i,d,g,mult);
 }

 if((d->flags&512)&&(e==RB_OK||e==RB_POOL_CLIPPED))p->base.sound(p->base.context,d->spawn_sound,o.x);
 return p->base.error=e;
}
static rb_status update(r5bt_pool*p,rb_bullet*b,rbt_state*s,r5bt_extra*x,float m,const rbt_program*program,uint32_t*selected){
 float mag;advance(p,b,s,x,m,program,selected);
 if(s->active&1){if(s->decel_timer<=16){mag=5.0f-(float)s->decel_timer*5.0f/16.0f;b->velocity=vec(b->angle,(mag+b->speed)*m);}else s->active&=~1u;s->decel_timer++;}
 if(s->active&16){if(s->vector_timer>=s->vector.duration)s->active&=~16u;else{b->velocity.x+=s->acceleration.x*m;b->velocity.y+=s->acceleration.y*m;if(fabsf(b->velocity.x)>0.0001f||fabsf(b->velocity.y)>0.0001f)b->angle=atan2f(b->velocity.y,b->velocity.x);}s->vector_timer++;}
 if(s->active&32){if(s->polar_timer>=s->polar.duration)s->active&=~32u;else{b->angle=norm_add(b->angle,m*s->polar.b);b->speed+=m*s->polar.a;b->velocity=vec(b->angle,m*b->speed);}s->polar_timer++;}
 if(s->active&64){if(s->direction_timer>=s->direction.duration){sound(p,program);s->completed++;if(s->completed>=s->direction.repeat)s->active&=~64u;b->angle+=s->direction.a;b->speed=s->direction.b;mag=b->speed;s->direction_timer=0;}else{mag=b->speed-((float)s->direction_timer*b->speed)/(float)s->direction.duration;}b->velocity=vec(b->angle,mag*m);s->direction_timer++;}
 if(s->active&128){if(!p->player_valid||!isfinite(p->player.x)||!isfinite(p->player.y))return RB_NEEDS_HOST;
  if(s->direction_timer>=s->direction.duration){sound(p,program);s->completed++;if(s->completed>=s->direction.repeat)s->active&=~128u;b->angle=norm_add(atan2f(p->player.y-b->position.y,p->player.x-b->position.x),s->direction.a);b->speed=s->direction.b;mag=b->speed;s->direction_timer=0;}else mag=b->speed-((float)s->direction_timer*b->speed)/(float)s->direction.duration;
  b->velocity=vec(b->angle,mag*m);s->direction_timer++;}
 if(s->active&2048){r5bt_metrics metrics;if(!r5bt_sprite_metrics(b->type,b->color,&metrics))return RB_BAD_INPUT;
  if(!r5bt_inside_playfield(b,metrics.width,metrics.height)){sound(p,program);if(b->position.x<0||b->position.x>=384)b->angle=norm_add(-b->angle-PI,0);if(b->position.y<0)b->angle=-b->angle;b->speed=x->bounce_speed;b->velocity=vec(b->angle,b->speed*m);x->bounces++;if(x->bounces>=x->bounce_limit)s->active&=~2048u;}}
 if(s->active&0x400000){if(b->position.x<0)b->position.x+=384;else if(b->position.x>384)b->position.x-=384;if(x->wrap_timer<=0)s->active^=0x400000;else x->wrap_timer--;}
 if(s->active&0x800000){if(b->position.y<0)b->position.y+=448;else if(b->position.y>448)b->position.y-=448;if(x->wrap_timer<=0)s->active^=0x800000;else x->wrap_timer--;}
 if(s->active&0x20000){if(s->wait_timer<=0)s->active&=~0x20000u;else s->wait_timer--;}
 return finite_b(b)?RB_OK:RB_BAD_INPUT;
}
rb_status r5bt_step_visit(r5bt_pool*p,float m,int freeze,r5bt_visit_fn visit,void*context){
 unsigned i,count=0;if(!p||!isfinite(m)||m<=0)return RB_BAD_INPUT;
 /* Original OnUpdate: slot 0, then 1535 down through 1. */
 for(i=0;i<RB_CAPACITY;i=i?rb_index_previous(&p->base,i):rb_index_previous(&p->base,RB_CAPACITY)){
  if(!rb_index_state(&p->base,i))continue;
  rb_status inert_status;
  if(p->extra[i].alpha_timer<=0&&campaign_bullet_try_inert(&p->base,i,&p->transforms[i],&p->extra[i].cull_delay,freeze,&inert_status)){
   ++count;if(inert_status)return p->base.error=inert_status;
   if(visit&&!visit(context,i))return p->base.error=RB_NEEDS_HOST;
   if(p->base.bullets[i].state){if(p->base.bullets[i].age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;p->base.bullets[i].age++;}
   continue;
  }
  rb_bullet b=p->base.bullets[i];rbt_state s;uint32_t selected=0;
  const rbt_state *source=&p->transforms[i];
  int despawning=b.state==5;
  int quiet=despawning||(b.state>=1&&b.state<5&&rb_sound_is_noop(p->base.sound)&&(b.state==1||rb_spawn_is_readonly(p->base.spawn_done)));
  if(despawning){s.index=source->index;s.active=source->active;}
  else if(quiet)rbt_quiet_load(&s,source);
  else s=*source;
  const rbt_program *program=quiet?&source->program:&s.program;
  r5bt_extra x=p->extra[i];rb_status e;count++;
  if(b.state>5||s.index>18||s.active&~ACTIVE_IMPLEMENTED||b.age==UINT32_MAX||x.cull_delay==INT_MIN)return p->base.error=RB_BAD_INPUT;
  if(program->transform_sound>=0&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if((b.flags&R5BT_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if(b.state==5){if(!visit)return p->base.error=RB_NEEDS_HOST;b.position.x+=b.velocity.x/2.f;b.position.y+=b.velocity.y/2.f;}
  if(b.state>1&&b.state<5){int done;float div=b.state==2?2.0f:b.state==3?2.5f:3.0f;b.position.x+=b.velocity.x/div;b.position.y+=b.velocity.y/div;
   if(!p->base.spawn_done)return p->base.error=RB_NEEDS_HOST;
   done=p->base.spawn_done(p->base.context,i,&b);if(done<0)return p->base.error=RB_NEEDS_HOST;b.spawn_ticks++;if(done)b.state=1;
  }
  if(b.state==1){e=update(p,&b,&s,&x,m,program,&selected);if(e)return p->base.error=e;if(x.cull_delay!=0)x.cull_delay--;if(!freeze){b.position.x+=b.velocity.x;b.position.y+=b.velocity.y;}}
  if(!finite_b(&b)||b.age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;
  if(b.state==1&&x.alpha_timer>0){--x.alpha_timer;x.alpha=255*(15-x.alpha_timer)/15;}
  if(quiet)rbt_store_changed(&p->base.bullets[i],&b,sizeof b);else{p->base.bullets[i]=b;rb_index_mark(&p->base,i);}if(!despawning){if(quiet)rbt_quiet_store(&p->transforms[i],&s,selected);else p->transforms[i]=s;}if(quiet)rbt_store_changed(&p->extra[i],&x,sizeof x);else p->extra[i]=x;
  if(visit&&!visit(context,i))return p->base.error=RB_NEEDS_HOST;
  if(p->base.bullets[i].state){if(p->base.bullets[i].age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;p->base.bullets[i].age++;}
 }p->base.active_count_snapshot=count;return p->base.error=RB_OK;
}
rb_status r5bt_step(r5bt_pool*p,float m,int freeze){return r5bt_step_visit(p,m,freeze,0,0);}
void r5bt_release(r5bt_pool*p,unsigned i){if(p&&i<RB_CAPACITY){uint16_t n=p->extra[i].offscreen_frames;rb_release(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));p->extra[i].offscreen_frames=n;}}
void r5bt_clear_slot(r5bt_pool*p,unsigned i){if(p&&i<RB_CAPACITY){memset(&p->base.bullets[i],0,sizeof(p->base.bullets[i]));rb_index_mark(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));}}
int r5bt_inside_playfield(const rb_bullet*b,float w,float h){
 if(!b||!isfinite(b->position.x)||!isfinite(b->position.y)||!isfinite(w)||!isfinite(h)||w<=0||h<=0)return -1;
 return !(w/2.0f+b->position.x<0.0f||b->position.x-w/2.0f>384.0f||h/2.0f+b->position.y<0.0f||b->position.y-h/2.0f>448.0f);
}
int r5bt_sprite_metrics(int type,int color,r5bt_metrics*out){
 r5bt_metrics m;
 if(!out||type<0||type>=21||color<0||color>=16||!sprite_dimensions[type][color][0])return 0;
 m.width=sprite_dimensions[type][color][0];m.height=sprite_dimensions[type][color][1];
 m.collision_x=m.collision_y=template_collision[type];m.draw_bucket=template_bucket[type];*out=m;return 1;
}
int r5bt_should_cull(r5bt_pool*p,unsigned i,int inside){
 rb_bullet*b;r5bt_extra*x;
 if(!p||i>=RB_CAPACITY||(inside!=0&&inside!=1))return -1;
 b=&p->base.bullets[i];x=&p->extra[i];
 if(!b->state||b->state>1)return 0;
 if(x->cull_checked&&x->last_cull_age==b->age)return x->cull_result;
 x->last_cull_age=b->age;x->cull_checked=1;x->cull_result=0;
 if(x->cull_delay!=0)return 0;
 if(inside)x->offscreen_frames=0;
 else if(p->transforms[i].active&(64u|128u|2048u)){
  x->offscreen_frames=(uint16_t)(x->offscreen_frames+1u);
  if(x->offscreen_frames>=128)x->cull_result=1;
 }else if(!x->offscreen_frames)x->cull_result=1;
 else x->offscreen_frames--;
 return x->cull_result;
}

int r5bt_reisen(r5bt_pool*p,int ex,unsigned mask,float angle,float speed){
 if(!p||(ex!=12&&ex!=14)||!isfinite(angle)||!isfinite(speed))return 0;
 for(unsigned i=0;i<RB_CAPACITY;i++){rb_bullet*b=&p->base.bullets[i];r5bt_extra*x=&p->extra[i];if(!b->state||!(b->flags&mask))continue;
 if(x->vm_type==1){x->vm_type=0;x->additive=1;x->sprite_offset+=16;x->collision_disabled=1;b->velocity=vec(ex==12?angle:b->angle,speed);if(ex==14)x->alpha=0;}
 else if(ex==14&&x->vm_type==0){x->vm_type=2;x->alpha=0;x->alpha_timer=15;}
 else{x->vm_type=1;x->additive=0;x->sprite_offset-=16;x->collision_disabled=0;b->velocity=vec(b->angle,b->speed);}
 }return 1;
}
int r5bt_slot_metrics(const r5bt_pool*p,unsigned i,r5bt_metrics*out){if(!p||i>=RB_CAPACITY||!out)return 0;const rb_bullet*b=&p->base.bullets[i];r5bt_metrics m;if(!r5bt_sprite_metrics(b->type,b->color,&m))return 0;if(p->extra[i].sprite_offset){if(b->type!=16||p->extra[i].sprite_offset!=16)return 0;m.width=16;m.height=14;}*out=m;return 1;}

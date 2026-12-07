#include "lastword_transforms.h"
#include <math.h>
#include "lastword_clock.h"
#include "../d15/accounting.h"
#include <string.h>
#include <stddef.h>
#include "../engine/quiet_transform.h"
#include <limits.h>
#include <float.h>
#include <stdlib.h>
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24
#error Binary32 required
#endif
#define PI 3.14159265358979323846f
#define ACTIVE_IMPLEMENTED (1u|16u|32u|64u|128u|1024u|2048u|0x20000u|0x400000u|0x800000u)
#define IMPLEMENTED (ACTIVE_IMPLEMENTED|RWBT_SET_CULL_DELAY|RWBT_SET_SPRITE|RWBT_PLAY_SOUND|0x40000u|0x100000u|0x200000u|0x1000000u)
#include "../d12/sprite_metrics.inc"
static int finite_b(const rb_bullet*b){return isfinite(b->angle)&&isfinite(b->speed)&&isfinite(b->velocity.x)&&isfinite(b->velocity.y)&&isfinite(b->position.x)&&isfinite(b->position.y);}
static rb_vec vec(float a,float m){return rb_vector_exact(a,m);}
static float norm_add(float a,float b){int i=0;a+=b;while(a>PI){a-=2.0f*PI;if(i++>16)break;}while(a< -PI){a+=2.0f*PI;if(i++>16)break;}return a;}
typedef struct {uint32_t idle,active;} ProgramGates;
static rwbt_pool *program_owner;
static ProgramGates *program_gates;
static ProgramGates program_masks(const rbt_program*p){
 ProgramGates masks={0};
 for(unsigned j=0;j<18;++j)if(p->records[j].kind){
  masks.idle|=UINT32_C(1)<<j;
  if(p->records[j].allow_while_active)masks.active|=UINT32_C(1)<<j;
 }return masks;
}
void rwbt_uncache_programs(rwbt_pool*p){if(program_owner==p)program_owner=NULL;}
void rwbt_cache_programs(rwbt_pool*p){
 program_owner=NULL;if(!p)return;
 if(!program_gates)program_gates=calloc(RB_CAPACITY,sizeof *program_gates);
 if(!program_gates)return;
 for(unsigned i=0;i<RB_CAPACITY;++i)program_gates[i]=p->base.bullets[i].state?
  program_masks(&p->transforms[i].program):(ProgramGates){0};
 program_owner=p;
}
static inline int idle_record_pending(const rwbt_pool*p,unsigned i,const rbt_state*s){
 if(program_owner==p){
  uint32_t mask=s->active?program_gates[i].active:program_gates[i].idle;
  return (mask&(UINT32_C(1)<<s->index))!=0;
 }
 const rbt_record*r=&s->program.records[s->index];
 return (!s->active||r->allow_while_active)&&r->kind;
}
void rwbt_init(rwbt_pool*p){if(p){rwbt_uncache_programs(p);rb_index_forget(&p->base);memset(p,0,sizeof(*p));}}
rb_status rwbt_validate(const rb_descriptor*d,const rbt_program*p){
 unsigned i;if(!d||!p||p->start_index>18)return RB_BAD_INPUT;
 if(p->start_index<18&&p->records[p->start_index].kind==0x2000000)return RB_BAD_INPUT;
 if(d->program!=0||d->flags&~(IMPLEMENTED|14u|512u|4096u))return RB_UNSUPPORTED;
 for(i=0;i<18;i++){const rbt_record*r=&p->records[i];
  if(r->kind!=0&&r->kind!=1&&r->kind!=16&&r->kind!=32&&r->kind!=64&&r->kind!=128&&r->kind!=1024&&r->kind!=2048&&r->kind!=0x1000000&&r->kind!=0x2000000&&r->kind!=0x20000&&r->kind!=0x40000&&r->kind!=0x400000&&r->kind!=0x800000&&r->kind!=RWBT_SET_CULL_DELAY&&r->kind!=RWBT_SET_SPRITE&&r->kind!=RWBT_PLAY_SOUND)return RB_UNSUPPORTED;
  if(r->kind==0x1000000&&(i>=17||p->records[i+1].kind!=0x2000000))return RB_BAD_INPUT;
  if(r->kind==0x2000000&&(i==0||p->records[i-1].kind!=0x1000000))return RB_BAD_INPUT;
  if(!isfinite(r->a)||!isfinite(r->b)||r->duration==INT_MAX)return RB_BAD_INPUT;
  if(r->kind==RWBT_SET_SPRITE){rwbt_metrics m;if(!rwbt_sprite_metrics(r->duration,r->repeat,&m))return RB_BAD_INPUT;}
  if(r->kind==RWBT_PLAY_SOUND&&r->duration<0)return RB_BAD_INPUT;
  if(r->kind==RWBT_SET_CULL_DELAY&&r->duration==INT_MIN)return RB_BAD_INPUT;
 }return RB_OK;
}
static void sound(rwbt_pool*p,const rbt_program*program){if(program->transform_sound>=0)p->base.sound(p->base.context,program->transform_sound,0.0f);}
static rb_status emit_internal(rwbt_pool*,const rb_descriptor*,const rbt_program*,rb_vec,rb_vec,float);
static rb_status advance(rwbt_pool*p,rb_bullet*b,rbt_state*s,rwbt_extra*x,float mult,const rbt_program*program,uint32_t*selected){
 while(s->index<18){rbt_record r=program->records[s->index];
  if(!r.kind||(!r.allow_while_active&&s->active))return RB_OK;
  if(!(b->flags&r.kind)){s->index++;continue;}
  /* These three records are immediate and tail-dispatch the following record.
     They never enter activeTransformFlags, so they cannot act as a WAIT. */
  if(r.kind==RWBT_SET_CULL_DELAY){x->cull_delay=r.duration;s->index++;continue;}
  if(r.kind==RWBT_SET_SPRITE){b->type=r.duration;b->color=r.repeat;x->anm_type=1;x->additive=0;x->alpha=255;x->sprite_offset=0;x->alpha_timer=0;x->alpha_fraction=0;x->sprite_generation++;s->index++;continue;}
  if(r.kind==RWBT_PLAY_SOUND){p->base.sound(p->base.context,r.duration,b->position.x);s->index++;continue;}
  if(r.kind==0x1000000){
   if(s->index>=17||program->records[s->index+1].kind!=0x2000000)return RB_BAD_INPUT;
   uint32_t packed=(uint32_t)r.duration;rbt_record secondary=program->records[s->index+1];
   rb_descriptor child={.mode=(rb_mode)((packed>>24)&127),.type=(int)((packed>>16)&255),.color=(int)((packed>>8)&255),.count1=(int16_t)r.repeat,.count2=(int16_t)secondary.duration,.speed1=r.a,.speed2=r.b,.angle=secondary.a,.angle_step=secondary.b,.flags=(uint32_t)secondary.repeat};
   rbt_program inherited=*program;inherited.start_index=packed&255;inherited.transform_sound=-1;
   p->child_patterns++;rb_status result=emit_internal(p,&child,&inherited,b->position,p->player,mult);
   if(result!=RB_OK&&result!=RB_POOL_CLIPPED)return result;if(result==RB_POOL_CLIPPED)p->child_clipped++;
   s->index+=2;
   /* Fade branch falls through the source's final index increment, whereas
      nonfade redispatches immediately after the consumed payload record. */
   if(packed&0x80000000u){b->state=5;s->index++;return RB_OK;}
   continue;
  }
  if(r.kind==0x2000000)return RB_BAD_INPUT;
  if(r.kind==0x40000){b->state=5;s->index++;return RB_OK;}if(selected)*selected=r.kind;s->active|=r.kind;
  switch(r.kind){
   case 1:s->decel_timer=0;x->decel_fraction=0;break;
   case 16:s->vector=r;s->vector_timer=0;x->vector_fraction=0;s->acceleration=vec(r.b> -990.0f?r.b:b->angle,mult*r.a);if(s->index)sound(p,program);break;
   case 32:s->polar=r;s->polar_timer=0;x->polar_fraction=0;if(s->index)sound(p,program);break;
   case 64:case 128:s->direction=r;if(r.b<= -999.0f)s->direction.b=b->speed;s->direction_timer=0;x->direction_fraction=0;s->completed=0;break;
   case 1024:case 2048:x->bounce_speed=r.a>=0?r.a:b->speed;x->bounce_limit=r.duration;x->bounces=0;break;
   case 0x20000:s->wait_timer=r.duration;x->wait_fraction=0;break;
   case 0x400000:case 0x800000:x->wrap_timer=r.duration;x->wrap_fraction=0;break;
  }s->index++;return RB_OK;
 }return RB_OK;
}
/* Unlike the older bulk adapter, source initializes transforms for each
   single allocation BEFORE advancing the cursor and emitting its sibling. */
static rb_status emit_internal(rwbt_pool*p,const rb_descriptor*d,const rbt_program*g,rb_vec o,rb_vec target,float mult){
 rb_status result=rwbt_validate(d,g);if(result)return result;
 if(!isfinite(o.x)||!isfinite(o.y)||!isfinite(target.x)||!isfinite(target.y)||(mult!=.25f&&mult!=1.f/3.f&&mult!=.5f&&mult!=1)||p->base.cursor>=RB_CAPACITY||d->mode>RB_RANDOM||d->mode<0||d->count1<1||d->count2<1||d->count1>32767||d->count2>32767||d->type<0||d->type>=21||d->color<0||d->color>=16||!isfinite(d->speed1)||!isfinite(d->speed2)||!isfinite(d->angle)||!isfinite(d->angle_step))return RB_BAD_INPUT;
 if((g->transform_sound>=0||(d->flags&(512|RWBT_PLAY_SOUND)))&&!p->base.sound)return RB_NEEDS_HOST;
 if((d->flags&14)&&!p->base.spawn_done)return RB_NEEDS_HOST;
 if(d->mode>=RB_RANDOM_ANGLE&&!p->base.random)return RB_NEEDS_HOST;
 if(p->base.active_count_snapshot>=RB_CAPACITY)return RB_POOL_CLIPPED;
  ProgramGates masks={0};if(program_owner==p)masks=program_masks(g);
 if(p->emission_depth>=18)return RB_BAD_INPUT;p->emission_depth++;
 float aimed=target.x==o.x&&target.y==o.y?PI/2:atan2f(target.y-o.y,target.x-o.x);
 for(int j=0;j<d->count2;j++)for(int k=0;k<d->count1;k++){
  unsigned slot=p->base.cursor,n=0;while(n<RB_CAPACITY&&p->base.bullets[slot].state){slot=(slot+1)%RB_CAPACITY;n++;}
  if(n==RB_CAPACITY){p->base.clipped++;result=RB_POOL_CLIPPED;goto done;}
  if(!p->emission_budget--){result=RB_BAD_INPUT;goto done;}
  float a=0,speed=d->speed1,u;
  if(d->count2>1)speed=d->speed1-(d->speed1-d->speed2)*(float)j/(float)d->count2;
  switch(d->mode){
   case RB_FAN_AIMED:case RB_FAN:a=d->count1&1?(float)((k+1)/2)*d->angle_step:(float)(k/2)*d->angle_step+d->angle_step*.5f;if(k&1)a=-a;if(d->mode==RB_FAN_AIMED)a+=aimed;a+=d->angle;break;
   case RB_CIRCLE_AIMED:case RB_CIRCLE:case RB_RANDOM_SPEED:if(d->mode==RB_CIRCLE_AIMED)a+=aimed;a+=(float)k*(PI*2)/(float)d->count1;a+=(float)j*d->angle_step+d->angle;if(d->mode==RB_RANDOM_SPEED){if(!p->base.random(p->base.context,&u)||!isfinite(u)||u<0||u>=1){result=RB_BAD_INPUT;goto done;}speed=u*(d->speed1-d->speed2)+d->speed2;}break;
   case RB_OFFSET_AIMED:case RB_OFFSET:if(d->mode==RB_OFFSET_AIMED)a+=aimed;a+=PI/(float)d->count1;a+=(float)k*(PI*2)/(float)d->count1;a+=d->angle;break;
   case RB_RANDOM_ANGLE:case RB_RANDOM:if(!p->base.random(p->base.context,&u)||!isfinite(u)||u<0||u>=1){result=RB_BAD_INPUT;goto done;}a=u*(d->angle-d->angle_step)+d->angle_step;if(d->mode==RB_RANDOM){if(!p->base.random(p->base.context,&u)||!isfinite(u)||u<0||u>=1){result=RB_BAD_INPUT;goto done;}speed=u*(d->speed1-d->speed2)+d->speed2;}break;
  }
  rb_bullet*b=&p->base.bullets[slot];rbt_state*t=&p->transforms[slot];rwbt_extra*x=&p->extra[slot];uint16_t off=x->offscreen_frames;
  memset(b,0,sizeof*b);memset(t,0,sizeof*t);memset(x,0,sizeof*x);x->offscreen_frames=off;x->spawn_type=d->type;x->spawn_color=d->color;x->anm_type=1;x->alpha=255;
   if(program_owner==p)program_gates[slot]=(ProgramGates){0};
  b->position=o;b->angle=norm_add(a,0);b->speed=speed;b->velocity=vec(a,speed*mult);b->flags=d->flags;b->type=d->type;b->color=d->color;b->state=1;rb_index_mark(&p->base,slot);
  if(d->flags&14){b->state=d->flags&2?2:d->flags&4?3:4;b->position.x-=b->velocity.x*4;b->position.y-=b->velocity.y*4;}
  if(!finite_b(b)){result=RB_BAD_INPUT;goto done;}t->program=*g;t->index=g->start_index;p->base.emitted++;
   if(program_owner==p)program_gates[slot]=masks;
  result=advance(p,b,t,x,mult,&t->program,NULL);if(result!=RB_OK)goto done;
  if(p->suppression_frames&&!(b->flags&0x1000u))b->state=5;
  /* Recursive child emission may have moved cursor. Source overwrites it with
     this particular parent's next slot when SpawnSingleBullet returns. */
  p->base.cursor=(slot+1)%RB_CAPACITY;
 }
 done:
 p->emission_depth--;if(d->flags&512)p->base.sound(p->base.context,d->spawn_sound,o.x);return result;
}
rb_status rwbt_emit(rwbt_pool*p,const rb_descriptor*d,const rbt_program*g,rb_vec o,rb_vec target,float mult){
 if(!p)return RB_BAD_INPUT;if(!p->emission_depth)p->emission_budget=RB_CAPACITY*18;
 p->player=target;p->player_valid=isfinite(target.x)&&isfinite(target.y);
 return p->base.error=emit_internal(p,d,g,o,target,mult);
}
static rb_status update(rwbt_pool*p,rb_bullet*b,rbt_state*s,rwbt_extra*x,float m,const rbt_program*program,uint32_t*selected){
 float mag;p->emission_budget=RB_CAPACITY*18;rb_status advance_status=advance(p,b,s,x,m,program,selected);if(advance_status)return advance_status;
 if(s->active&1){if(s->decel_timer<=16){mag=5.0f-rwc_value(s->decel_timer,x->decel_fraction)*5.0f/16.0f;b->velocity=vec(b->angle,(mag+b->speed)*m);}else s->active&=~1u;if(!rwc_tick_parts_i32(&s->decel_timer,&x->decel_fraction,m))return RB_BAD_INPUT;}
 if(s->active&16){if(s->vector_timer>=s->vector.duration)s->active&=~16u;else{b->velocity.x+=s->acceleration.x*m;b->velocity.y+=s->acceleration.y*m;if(fabsf(b->velocity.x)>0.0001f||fabsf(b->velocity.y)>0.0001f)b->angle=atan2f(b->velocity.y,b->velocity.x);}if(!rwc_tick_parts_i32(&s->vector_timer,&x->vector_fraction,m))return RB_BAD_INPUT;}
 if(s->active&32){if(s->polar_timer>=s->polar.duration)s->active&=~32u;else{b->angle=norm_add(b->angle,m*s->polar.b);b->speed+=m*s->polar.a;b->velocity=vec(b->angle,m*b->speed);}if(!rwc_tick_parts_i32(&s->polar_timer,&x->polar_fraction,m))return RB_BAD_INPUT;}
 if(s->active&64){if(s->direction_timer>=s->direction.duration){sound(p,program);s->completed++;if(s->completed>=s->direction.repeat)s->active&=~64u;b->angle+=s->direction.a;b->speed=s->direction.b;mag=b->speed;s->direction_timer=0;x->direction_fraction=0;}else{mag=b->speed-(rwc_value(s->direction_timer,x->direction_fraction)*b->speed)/(float)s->direction.duration;}b->velocity=vec(b->angle,mag*m);if(!rwc_tick_parts_i32(&s->direction_timer,&x->direction_fraction,m))return RB_BAD_INPUT;}
 if(s->active&128){if(!p->player_valid||!isfinite(p->player.x)||!isfinite(p->player.y))return RB_NEEDS_HOST;
  if(s->direction_timer>=s->direction.duration){sound(p,program);s->completed++;if(s->completed>=s->direction.repeat)s->active&=~128u;b->angle=norm_add(atan2f(p->player.y-b->position.y,p->player.x-b->position.x),s->direction.a);b->speed=s->direction.b;mag=b->speed;s->direction_timer=0;x->direction_fraction=0;}else mag=b->speed-(rwc_value(s->direction_timer,x->direction_fraction)*b->speed)/(float)s->direction.duration;
  b->velocity=vec(b->angle,mag*m);if(!rwc_tick_parts_i32(&s->direction_timer,&x->direction_fraction,m))return RB_BAD_INPUT;}
 if(s->active&(1024|2048)){rwbt_metrics metrics;if(!rwbt_sprite_metrics(b->type,b->color,&metrics))return RB_BAD_INPUT;
  if(!rwbt_inside_playfield(b,metrics.width,metrics.height)){sound(p,program);if(b->position.x<0||b->position.x>=384)b->angle=norm_add(-b->angle-PI,0);if(b->position.y<0||(b->position.y>=448&&(s->active&1024)))b->angle=-b->angle;b->speed=x->bounce_speed;b->velocity=vec(b->angle,b->speed*m);x->bounces++;if(x->bounces>=x->bounce_limit)s->active&=~(1024u|2048u);}}
 if(s->active&0x400000){if(b->position.x<0)b->position.x+=384;else if(b->position.x>384)b->position.x-=384;if(x->wrap_timer<=0)s->active&=~0x400000u;else if(!rwc_dec_parts(&x->wrap_timer,&x->wrap_fraction,1,m))return RB_BAD_INPUT;}
 if(s->active&0x800000){if(b->position.y<0)b->position.y+=448;else if(b->position.y>448)b->position.y-=448;if(x->wrap_timer<=0)s->active&=~0x800000u;else if(!rwc_dec_parts(&x->wrap_timer,&x->wrap_fraction,1,m))return RB_BAD_INPUT;}
 if(s->active&0x20000){if(s->wait_timer<=0)s->active&=~0x20000u;else if(!rwc_dec_parts_i32(&s->wait_timer,&x->wait_fraction,1,m))return RB_BAD_INPUT;}
 return finite_b(b)?RB_OK:RB_BAD_INPUT;
}
#include "lastword_idle_step.inc"
/* A reachable child emitter may call arbitrary RNG and reenter this pool.
 * Keep its original full snapshot path. The conservative scan may reject
 * borrowing earlier than necessary, but cannot skip an observable callback. */
static int borrow_program(const rb_bullet*b,const rbt_state*s,const rb_pool*p){
 if(b->state<1||b->state>4||!rb_sound_is_noop(p->sound)||
    (b->state!=1&&!rb_spawn_is_readonly(p->spawn_done)))return 0;
 if(b->flags&UINT32_C(0x1000000))for(unsigned j=s->index;j<18;j++)if(s->program.records[j].kind==UINT32_C(0x1000000))return 0;
 return 1;
}
/* Keep the uncommon snapshot/callback path outside the common idle loop.
 * This preserves its commit/error order without reserving a full rbt_state
 * snapshot in the fast loop's stack frame. */
static __attribute__((noinline,cold)) rb_status step_snapshot(rwbt_pool*p,unsigned i,float m,int freeze,rwbt_visit_fn visit,void*ctx){
  rb_bullet b=p->base.bullets[i];rbt_state s;uint32_t selected=0;int despawning=b.state==5;
  const rbt_state*source=&p->transforms[i];int quiet=despawning||borrow_program(&b,source,&p->base);
  if(despawning){s.index=source->index;s.active=source->active;}
  else if(quiet)rbt_quiet_load(&s,source);else s=*source;
  const rbt_program*program=quiet?&source->program:&s.program;
  rwbt_extra x=p->extra[i];rb_status e;
  if(b.state>5||s.index>19||s.active&~ACTIVE_IMPLEMENTED||b.age==UINT32_MAX||x.cull_delay==INT_MIN)return p->base.error=RB_BAD_INPUT;
  if(program->transform_sound>=0&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if((b.flags&RWBT_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  x.active_this_frame=0;x.collision_age=x.active_age;if(x.anm_type==2&&x.alpha_timer<15){if(!rwc_tick_parts(&x.alpha_timer,&x.alpha_fraction,m))return p->base.error=RB_BAD_INPUT;x.alpha=(int)(rwc_value(x.alpha_timer,x.alpha_fraction)*17.f);if(x.alpha>255)x.alpha=255;}
  if(b.state==5){b.position.x+=b.velocity.x/2;b.position.y+=b.velocity.y/2;int done=rca_despawn_done(b.type,b.color,(unsigned)x.despawn_calls,0,0);if(done<0)return p->base.error=RB_BAD_INPUT;if(done){rwbt_release(p,i);return RB_OK;}if(!rwc_tick_parts(&x.despawn_calls,&x.despawn_fraction,m))return p->base.error=RB_BAD_INPUT;}
  else if(b.state>1){if(!rwc_dec_parts(&x.active_age,&x.active_fraction,1,m))return p->base.error=RB_BAD_INPUT;x.collision_age=x.active_age;int done;float div=b.state==2?2.0f:b.state==3?2.5f:3.0f;b.position.x+=b.velocity.x/div;b.position.y+=b.velocity.y/div;
   if(!p->base.spawn_done)return p->base.error=RB_NEEDS_HOST;
   done=p->base.spawn_done(p->base.context,i,&b);if(done<0)return p->base.error=RB_NEEDS_HOST;{int ticks=(int)b.spawn_ticks;if(!rwc_tick_parts(&ticks,&x.spawn_fraction,m))return p->base.error=RB_BAD_INPUT;b.spawn_ticks=(unsigned)ticks;}if(done)b.state=1;
  }
  if(b.state==1){x.active_this_frame=1;e=update(p,&b,&s,&x,m,program,&selected);if(e)return p->base.error=e;if(x.cull_delay!=0)x.cull_delay--;if(!freeze){b.position.x+=b.velocity.x;b.position.y+=b.velocity.y;}}
  if(!finite_b(&b)||b.age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;
  b.age++;
  if(quiet)rbt_store_changed(&p->base.bullets[i],&b,sizeof b);else{p->base.bullets[i]=b;rb_index_mark(&p->base,i);}
  if(!despawning){if(quiet)rbt_quiet_store(&p->transforms[i],&s,selected);else p->transforms[i]=s;}
  if(quiet)rbt_store_changed(&p->extra[i],&x,sizeof x);else p->extra[i]=x;if(visit&&!visit(ctx,p,i))return p->base.error=RB_NEEDS_HOST;if(p->base.bullets[i].state&&!rwc_tick_parts(&p->extra[i].active_age,&p->extra[i].active_fraction,m))return p->base.error=RB_BAD_INPUT;
 return RB_OK;
}
__attribute__((always_inline)) inline rb_status rwbt_step_visit(rwbt_pool*p,float m,int freeze,rwbt_visit_fn visit,void*ctx){
 unsigned i,count=0;if(!p||(m!=0&&m!=.25f&&m!=.5f&&m!=1.f/3.f&&m!=1))return RB_BAD_INPUT;
 p->base.active_count_snapshot=0;
 /* Original OnUpdate: slot 0, then 1535 down through 1. */
 for(i=rb_index_state(&p->base,0)?0:rb_index_previous(&p->base,RB_CAPACITY);i<RB_CAPACITY;
     i=rb_index_previous(&p->base,i?i:RB_CAPACITY)){
  count++;p->base.active_count_snapshot=count;
  rb_status result;
  if(!try_idle_step(p,i,m,freeze,visit,ctx,&result))result=step_snapshot(p,i,m,freeze,visit,ctx);
  if(result)return p->base.error=result;
 }p->base.active_count_snapshot=count;if(p->suppression_frames>0)p->suppression_frames--;return p->base.error=RB_OK;
}
rb_status rwbt_step(rwbt_pool*p,float m,int f){return rwbt_step_visit(p,m,f,0,0);}
void rwbt_release(rwbt_pool*p,unsigned i){if(p&&i<RB_CAPACITY){uint16_t n=p->extra[i].offscreen_frames;rb_release(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));p->extra[i].offscreen_frames=n;if(program_owner==p)program_gates[i]=(ProgramGates){0};}}
void rwbt_clear_slot(rwbt_pool*p,unsigned i){if(p&&i<RB_CAPACITY){memset(&p->base.bullets[i],0,sizeof(p->base.bullets[i]));rb_index_mark(&p->base,i);memset(&p->transforms[i],0,sizeof(p->transforms[i]));memset(&p->extra[i],0,sizeof(p->extra[i]));if(program_owner==p)program_gates[i]=(ProgramGates){0};}}
__attribute__((always_inline)) inline int rwbt_inside_playfield(const rb_bullet*b,float w,float h){
 if(!b||!isfinite(b->position.x)||!isfinite(b->position.y)||!isfinite(w)||!isfinite(h)||w<=0||h<=0)return -1;
 return !(w/2.0f+b->position.x<0.0f||b->position.x-w/2.0f>384.0f||h/2.0f+b->position.y<0.0f||b->position.y-h/2.0f>448.0f);
}
__attribute__((always_inline)) inline int rwbt_sprite_metrics(int type,int color,rwbt_metrics*out){
 rwbt_metrics m;
 if(!out||type<0||type>=21||color<0||color>=16||!sprite_dimensions[type][color][0])return 0;
 m.width=sprite_dimensions[type][color][0];m.height=sprite_dimensions[type][color][1];
 m.collision_x=m.collision_y=template_collision[type];m.draw_bucket=template_bucket[type];*out=m;return 1;
}
__attribute__((always_inline)) inline int rwbt_should_cull(rwbt_pool*p,unsigned i,int inside){
 rb_bullet*b;rwbt_extra*x;
 if(!p||i>=RB_CAPACITY||(inside!=0&&inside!=1))return -1;
 b=&p->base.bullets[i];x=&p->extra[i];
 if(!b->state||!x->active_this_frame)return 0;
 if(x->cull_checked&&x->last_cull_age==b->age)return x->cull_result;
  x->last_cull_age=b->age;if(x->cull_checked!=1)x->cull_checked=1;if(x->cull_result)x->cull_result=0;
 if(x->cull_delay!=0)return 0;
 if(inside)x->offscreen_frames=0;
 else if(p->transforms[i].active&(64u|128u|1024u|2048u)){
  x->offscreen_frames=(uint16_t)(x->offscreen_frames+1u);
  if(x->offscreen_frames>=128)x->cull_result=1;
 }else if(!x->offscreen_frames)x->cull_result=1;
 else x->offscreen_frames--;
 return x->cull_result;
}

__attribute__((always_inline)) inline int rwbt_slot_metrics(const rwbt_pool*p,unsigned i,rwbt_metrics*out){if(!p||i>=RB_CAPACITY||!out)return 0;const rb_bullet*b=&p->base.bullets[i];rwbt_metrics m;if(!rwbt_sprite_metrics(b->type,b->color,&m))return 0;if(p->extra[i].sprite_offset){if(b->type!=16||p->extra[i].sprite_offset!=16)return 0;m.width=16;m.height=14;}*out=m;return 1;}

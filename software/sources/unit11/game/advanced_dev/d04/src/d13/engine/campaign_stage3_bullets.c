#include "campaign_stage3_bullets.h"
/* Source implementation is shared without layout casts or arithmetic rewrites. */
#include "../d29/stage3_transforms.c"
rb_status campaign_stage3_bullet_step(r3bt_pool*p,float m,int freeze,CampaignStage3BulletVisit visit,void*ctx){
 unsigned i,count=0;if(!p||!isfinite(m)||m<=0)return RB_BAD_INPUT;
 /* Original OnUpdate: slot 0, then 1535 down through 1. */
 for(i=0;i<RB_CAPACITY;i=i?rb_index_previous(&p->base,i):rb_index_previous(&p->base,RB_CAPACITY)){
  if(!rb_index_state(&p->base,i))continue;
  rb_status inert_status;
  if(campaign_bullet_try_inert(&p->base,i,&p->transforms[i],&p->extra[i].cull_delay,freeze,&inert_status)){
   ++count;if(inert_status)return p->base.error=inert_status;
   if(visit&&!visit(ctx,i))return p->base.error=RB_NEEDS_HOST;
   if(p->base.bullets[i].state)p->base.bullets[i].age++;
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
  r3bt_extra x=p->extra[i];rb_status e;count++;
  if(b.state>5||s.index>18||s.active&~ACTIVE_IMPLEMENTED||b.age==UINT32_MAX||x.cull_delay==INT_MIN)return p->base.error=RB_BAD_INPUT;
  if(program->transform_sound>=0&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if((b.flags&R3BT_PLAY_SOUND)&&!p->base.sound)return p->base.error=RB_NEEDS_HOST;
  if(b.state>1&&b.state<5){int done;float div=b.state==2?2.0f:b.state==3?2.5f:3.0f;b.position.x+=b.velocity.x/div;b.position.y+=b.velocity.y/div;
   if(!p->base.spawn_done)return p->base.error=RB_NEEDS_HOST;
   done=p->base.spawn_done(p->base.context,i,&b);if(done<0)return p->base.error=RB_NEEDS_HOST;b.spawn_ticks++;if(done)b.state=1;
  }
  if(b.state==5&&!freeze){b.position.x+=b.velocity.x/2;b.position.y+=b.velocity.y/2;}
  if(b.state==1){e=update(p,&b,&s,&x,m,program,&selected);if(e)return p->base.error=e;if(x.cull_delay!=0)x.cull_delay--;if(!freeze){b.position.x+=b.velocity.x;b.position.y+=b.velocity.y;}}
  if(!finite_b(&b)||b.age==UINT32_MAX)return p->base.error=RB_BAD_INPUT;
  if(quiet)rbt_store_changed(&p->base.bullets[i],&b,sizeof b);else{p->base.bullets[i]=b;rb_index_mark(&p->base,i);}if(!despawning){if(quiet)rbt_quiet_store(&p->transforms[i],&s,selected);else p->transforms[i]=s;}if(quiet)rbt_store_changed(&p->extra[i],&x,sizeof x);else p->extra[i]=x;
  if(visit&&!visit(ctx,i))return p->base.error=RB_NEEDS_HOST;
  if(p->base.bullets[i].state)p->base.bullets[i].age++;
 }p->base.active_count_snapshot=count;return p->base.error=RB_OK;
}

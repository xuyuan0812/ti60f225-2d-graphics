/* State5 has no transform/spawn callback before commit. Retain its complete
 * visible animation and original failure/release order without whole snapshots. */
static inline int despawn_clock_tick(int*c,float*f,float m){
 if(m==1){
  union {float value;uint32_t bits;} fraction={.value=*f};
  if(!(fraction.bits&UINT32_C(0x7fffffff))){
   if(*c==INT_MAX)return 0;
   ++*c;return 1;
  }
 }
 return rfc_tick_parts(c,f,m);
}
static __attribute__((noinline,cold)) rb_status step_despawning(r6bt_pool*p,unsigned i,
 float m,r6bt_visit_fn visit,void*ctx){
 rb_bullet*b=&p->base.bullets[i];const rbt_state*s=&p->transforms[i];r6bt_extra*x=&p->extra[i];
 if(s->index>18||(s->active&~ACTIVE_IMPLEMENTED)||b->age==UINT32_MAX||x->cull_delay==INT_MIN)
  return p->base.error=RB_BAD_INPUT;
 if((s->program.transform_sound>=0||(b->flags&R6BT_PLAY_SOUND))&&!p->base.sound)
  return p->base.error=RB_NEEDS_HOST;
 float px=b->position.x+b->velocity.x/2,py=b->position.y+b->velocity.y/2;
 /* The frozen path performs both moves even when release/error follows.
  * Volatile stores retain that FP work and its flags on these early exits. */
 volatile float evaluated_positions[2]={px,py};
 (void)evaluated_positions;
 int done=rca_despawn_done(b->type,b->color,(unsigned)x->despawn_calls,0,0);
 if(done<0)return p->base.error=RB_BAD_INPUT;
 if(done){r6bt_release(p,i);return RB_OK;}
 int calls=x->despawn_calls;float fraction=x->despawn_fraction;
 if(!despawn_clock_tick(&calls,&fraction,m))return p->base.error=RB_BAD_INPUT;
 if(!isfinite(b->angle)||!isfinite(b->speed)||!isfinite(b->velocity.x)||
    !isfinite(b->velocity.y)||!isfinite(px)||!isfinite(py))return p->base.error=RB_BAD_INPUT;
 b->position.x=px;b->position.y=py;b->age++;
 x->active_this_frame=0;x->collision_age=x->active_age;
 x->despawn_calls=calls;x->despawn_fraction=fraction;
 if(visit&&!visit(ctx,p,i))return p->base.error=RB_NEEDS_HOST;
 if(p->base.bullets[i].state&&!despawn_clock_tick(&p->extra[i].active_age,&p->extra[i].active_fraction,m))
  return p->base.error=RB_BAD_INPUT;
 return RB_OK;
}

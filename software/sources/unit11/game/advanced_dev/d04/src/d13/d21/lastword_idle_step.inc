/* Blocked NONE/WAIT/POLAR and incomplete DIRECTION have no pre-commit callback.
 * Last Word also advances its independent alpha clock before the transform.
 * Fallible operations use locals; fallback preserves original error ordering. */
static inline int idle_tick(int*c,float*f,float m){
 if(m==1&&*f==0){if(*c==INT_MAX)return 0;(*c)++;return 1;}
 return rwc_tick_parts(c,f,m);
}
static inline __attribute__((always_inline)) int try_idle_step(rwbt_pool*p,unsigned i,float m,
 int freeze,rwbt_visit_fn visit,void*ctx,rb_status*result){
 rb_bullet*b=&p->base.bullets[i];rbt_state*s=&p->transforms[i];rwbt_extra*x=&p->extra[i];
  if(b->state!=1||s->index>19||(s->active&~UINT32_C(0x20060))||
    b->age==UINT32_MAX||x->cull_delay==INT_MIN)return 0;
 if(!p->base.sound&&(s->program.transform_sound>=0||(b->flags&RWBT_PLAY_SOUND)))return 0;
 if(s->index<18&&idle_record_pending(p,i,s))return 0;
  /* Validate all six resulting fields below, before committing. No callback
   * runs on this path; invalid results fall back with the original pool intact. */
  /* Direction completion calls sound before commit: keep its snapshot path. */
  if((s->active&64)&&s->direction_timer>=s->direction.duration)return 0;
 int alpha_timer=0,alpha=0;float alpha_fraction=0;
 int fading=x->anm_type==2&&x->alpha_timer<15;
 if(fading){
   alpha_timer=x->alpha_timer;alpha=x->alpha;alpha_fraction=x->alpha_fraction;
   if(alpha_timer<0||!idle_tick(&alpha_timer,&alpha_fraction,m))return 0;
  alpha=(int)(rwc_value(alpha_timer,alpha_fraction)*17.f);if(alpha>255)alpha=255;
 }
 uint32_t active=s->active;int32_t wait=0;float fraction=0;
  float angle=b->angle,speed=b->speed;rb_vec velocity=b->velocity;
  int polar=0,direction=0;
  float polar_fraction=0,direction_fraction=0;
  if(active&32){
   polar=s->polar_timer;polar_fraction=x->polar_fraction;
   if(polar>=s->polar.duration)active&=~32u;
   else{angle=norm_add(angle,m*s->polar.b);speed+=m*s->polar.a;velocity=vec(angle,m*speed);}
   if(!idle_tick(&polar,&polar_fraction,m))return 0;
  }
  if(active&64){
   direction=s->direction_timer;direction_fraction=x->direction_fraction;
   float mag=speed-(rwc_value(direction,direction_fraction)*speed)/(float)s->direction.duration;
   velocity=vec(angle,mag*m);
   if(!idle_tick(&direction,&direction_fraction,m))return 0;
  }
  if(active&0x20000){wait=s->wait_timer;fraction=x->wait_fraction;if(wait<=0)active&=~0x20000u;else if(m==1&&fraction==0)wait--;else if(!rwc_dec_parts_i32(&wait,&fraction,1,m))return 0;}
  if(!target_finite_4f(angle,speed,velocity.x,velocity.y))return 0;
 float px=b->position.x,py=b->position.y;
  if(!freeze){px+=velocity.x;py+=velocity.y;}
 if(!target_finite_2f(px,py))return 0;
 if(p->emission_budget!=RB_CAPACITY*18)p->emission_budget=RB_CAPACITY*18;
 if(fading){x->alpha_timer=alpha_timer;x->alpha_fraction=alpha_fraction;x->alpha=alpha;}
  x->collision_age=x->active_age;if(x->active_this_frame!=1)x->active_this_frame=1;
 if(x->cull_delay)x->cull_delay--;
  if(!freeze){b->position.x=px;b->position.y=py;}b->age++;
  if(s->active&32){b->angle=angle;b->speed=speed;s->polar_timer=polar;if(m!=1)x->polar_fraction=polar_fraction;}
  if(s->active&(32|64))b->velocity=velocity;
  if(s->active&64){s->direction_timer=direction;if(m!=1)x->direction_fraction=direction_fraction;}
  if(s->active&0x20000){if(s->wait_timer!=wait)s->wait_timer=wait;if(m!=1)x->wait_fraction=fraction;}
  if(s->active!=active)s->active=active;
 if(visit&&!visit(ctx,p,i)){*result=RB_NEEDS_HOST;return 1;}
  *result=p->base.bullets[i].state&&!idle_tick(&p->extra[i].active_age,&p->extra[i].active_fraction,m)?RB_BAD_INPUT:RB_OK;
 return 1;
}

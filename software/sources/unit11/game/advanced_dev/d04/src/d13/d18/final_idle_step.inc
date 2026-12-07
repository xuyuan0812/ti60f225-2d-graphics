/* Blocked NONE/WAIT/POLAR and incomplete DIRECTION cannot call a host before
 * commit. Keep fallible work local; completion/other transforms retain the
 * original snapshot path, including sound and spawn callbacks. */
static inline int idle_tick(int*c,float*f,float m){
 if(m==1&&*f==0){if(*c==INT_MAX)return 0;(*c)++;return 1;}
 return rfc_tick_parts(c,f,m);
}
static inline __attribute__((always_inline)) int try_idle_step(r6bt_pool*p,unsigned i,float m,
 int freeze,r6bt_visit_fn visit,void*ctx,rb_status*result){
 rb_bullet*b=&p->base.bullets[i];rbt_state*s=&p->transforms[i];r6bt_extra*x=&p->extra[i];
 unsigned cached=m==1&&p->terminal_cache_enabled?
  (p->program_cache[i>>4]>>((i&15)*2))&3u:0;
 int terminal=cached==3;
 if(b->state!=1||b->age==UINT32_MAX||x->cull_delay==INT_MIN)return 0;
 if(!cached){
 if(s->index>18||(s->active&~UINT32_C(0x20060)))return 0;
 if(!p->base.sound&&(s->program.transform_sound>=0||(b->flags&R6BT_PLAY_SOUND)))return 0;
 if(s->index<18){const rbt_record*r=&s->program.records[s->index];
  if(r->kind&&(!s->active||r->allow_while_active))return 0;
 }
 }
 if(!terminal&&(s->active&64)&&s->direction_timer>=s->direction.duration)return 0;
 uint32_t original_active=terminal?0:s->active,active=original_active;int32_t wait=0;float fraction=0;
 float angle=b->angle,speed=b->speed;rb_vec velocity=b->velocity;
 int polar=0,direction=0;float polar_fraction=0,direction_fraction=0;
 if(active&32){
  polar=s->polar_timer;polar_fraction=x->polar_fraction;
  if(polar>=s->polar.duration)active&=~32u;
  else{angle=norm_add(angle,m*s->polar.b);speed+=m*s->polar.a;velocity=rb_vector_slot_exact(i,angle,m*speed);}
  if(!idle_tick(&polar,&polar_fraction,m))return 0;
 }
 if(active&64){
  direction=s->direction_timer;direction_fraction=x->direction_fraction;
  float mag=speed-(rfc_value(direction,direction_fraction)*speed)/(float)s->direction.duration;
  velocity=rb_vector_slot_exact(i,angle,mag*m);
  if(!idle_tick(&direction,&direction_fraction,m))return 0;
 }
 if(active&0x20000){wait=s->wait_timer;fraction=x->wait_fraction;
  if(wait<=0)active&=~0x20000u;
  else if(m==1&&fraction==0)wait--;
  else if(!rfc_dec_parts_i32(&wait,&fraction,1,m))return 0;
 }
 if(!target_finite_4f(angle,speed,velocity.x,velocity.y))return 0;
 float px=b->position.x,py=b->position.y;
 if(!freeze){px+=velocity.x;py+=velocity.y;}
 if(!target_finite_2f(px,py))return 0;
 x->collision_age=x->active_age;if(x->active_this_frame!=1)x->active_this_frame=1;
 if(x->cull_delay)x->cull_delay--;
 if(!freeze){b->position.x=px;b->position.y=py;}b->age++;
 if(original_active&32){b->angle=angle;b->speed=speed;s->polar_timer=polar;if(m!=1)x->polar_fraction=polar_fraction;}
 if(original_active&(32|64))b->velocity=velocity;
 if(original_active&64){s->direction_timer=direction;if(m!=1)x->direction_fraction=direction_fraction;}
 if(original_active&0x20000){if(s->wait_timer!=wait)s->wait_timer=wait;if(m!=1)x->wait_fraction=fraction;}
 if(original_active!=active)s->active=active;
 if(p->terminal_cache_enabled&&!terminal&&!active)terminal_mark(p,i);
 if(visit&&!visit(ctx,p,i)){*result=RB_NEEDS_HOST;return 1;}
 *result=p->base.bullets[i].state&&!idle_tick(&p->extra[i].active_age,&p->extra[i].active_fraction,m)?RB_BAD_INPUT:RB_OK;
 return 1;
}

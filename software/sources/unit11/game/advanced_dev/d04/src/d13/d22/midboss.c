#include "midboss.h"
#include <math.h>
#include <string.h>
static int fail(rmp_state*s,rmp_error e){s->error=e;return 0;}
static int send(rmp_state*s,rmp_event*e){if(!s->event(s->context,e))return fail(s,RMP_HOST_FAILED);return 1;}
static int presentation(rmp_state*s,unsigned sub,unsigned age,unsigned off,unsigned op,const float*a,unsigned n){
 rmp_event e={0};e.kind=RMP_PRESENTATION;e.sub=sub;e.age=age;e.source_offset=off;e.opcode=op;
 if(n)memcpy(e.args,a,n*sizeof(float));return send(s,&e);
}
static int random_angle(rmp_state*s,float*a){if(!s->random_angle||!s->random_angle(s->context,a)||!isfinite(*a)||*a < -3.1415927410125732f||*a >3.1415927410125732f)return fail(s,RMP_RNG_MISSING);return 1;}
static int shoot(rmp_state*s,unsigned sub,unsigned age,unsigned off,rb_descriptor d,rbt_program p,rm_vec pos){
 if(!isfinite(s->player.x)||!isfinite(s->player.y))return fail(s,RMP_BAD_INPUT);
 float dx=pos.x-s->player.x,dy=pos.y-s->player.y;if(dx*dx+dy*dy<1024.f)return 1;
 p.transform_sound=25;d.spawn_sound=7;
 rmp_event e={0};e.kind=RMP_SHOT;e.sub=sub;e.age=age;e.source_offset=off;e.shot=d;e.transforms=p;e.origin=(rb_vec){pos.x,pos.y};
 if(rb_apply_rank(&e.shot,&(rb_rank_influence){0,0,0,0,-.15f,.15f},s->rank,0)!=RB_OK)return fail(s,RMP_BAD_INPUT);
 if(!send(s,&e))return 0;++s->shots;return 1;
}
static rb_descriptor descriptor(rb_mode mode,int type,int color,int n,int m,float speed,float angle,float step,unsigned flags){
 rb_descriptor d={0};d.mode=mode;d.type=type;d.color=color;d.count1=n;d.count2=m;d.speed1=speed;d.speed2=.5f;d.angle=angle;d.angle_step=step;d.flags=flags;return d;
}
static int fan(rmp_state*s,unsigned t){
 float a;if(!random_angle(s,&a))return 0;a=a*.03999999910593033f+(t?1.5707963705062866f:-1.5707963705062866f);
 static const float speeds[]={.800000011920929f,1.2000000476837158f,1.600000023841858f,2.f};
 static const float final[]={1.5f,1.399999976158142f,1.2999999523162842f,1.2000000476837158f};
 for(unsigned i=0;i<4;i++){rbt_program p={0};p.records[0]=(rbt_record){.a=t?-1.5707963705062866f:1.5707963705062866f,.b=final[i],.duration=40+10*(int)i,.repeat=1,.kind=64};
  rb_descriptor d=descriptor(RB_FAN_AIMED,2,t?8:13,10,1,speeds[i],a,.3141592741012573f,578);
  if(!shoot(s,16,t,(t?8008:6476)+84*i,d,p,s->motion.world))return 0;
 }return 1;
}
static int burst(rmp_state*s,unsigned t){
 float angles[2]={t==240?1.9634953737258911f:1.1780972480773926f,1.5707963705062866f};
 for(unsigned k=0;k<2;k++){
  rbt_program p={0};float turn=-.003272492438554764f;if((t==400) != (k==1))turn=-turn;
  p.records[0]=(rbt_record){.a=-.01666666753590107f,.b=turn,.duration=60,.repeat=-1,.kind=32};
  p.records[1]=(rbt_record){.a=.02500000037252903f,.b=-999.9000244140625f,.duration=60,.repeat=-1,.kind=16};
  for(unsigned j=0;j<2;j++){
   rb_descriptor d=descriptor(RB_FAN,3,(t==240?8:6)-(int)j,j?2:3,j?6:5,2.f,angles[k],j?1.0471975803375244f:.03490658476948738f,562);d.speed2=.8999999761581421f;
   unsigned off=(t==240?9456:10056)+260*k+132*j;
   if(!shoot(s,16,t,off,d,p,s->motion.world))return 0;
  }
 }return 1;
}
static int integrate(rmp_state*s,rm_motion*m,int actual){if(!rm_tick(m,!actual))return fail(s,RMP_MOTION_FAILED);return 1;}
static int spawn_familiars(rmp_state*s,unsigned sub){
 static const float a[]={0,3.1415927410125732f,1.5707963705062866f,-1.5707963705062866f};
 for(unsigned j=0;j<4;j++){
  unsigned i=(sub==19?0:4)+j;rmp_familiar*f=&s->familiars[i];if(f->active)return fail(s,RMP_UNSUPPORTED);
  memset(f,0,sizeof*f);f->active=1;f->sub=sub;f->id=i+1;f->age=1;
  if(!rm_init(&f->motion,(rm_vec){0,0},s->motion.position,0)||!rm_orbit(&f->motion,100,(rm_vec){0,0},a[j],0,sub==19?-.02617993950843811f:.02617993950843811f,sub==19?.64f:1.28f)||!integrate(s,&f->motion,0))return 0;
  rmp_event e={0};e.kind=RMP_FAMILIAR_SPAWN;e.actor=i+1;e.sub=sub;e.source_offset=(sub==19?10600:10844)+56*j;e.args[0]=100;e.args[1]=1;e.args[2]=100;e.args[3]=56;e.args[4]=24;e.args[5]=16;
  if(!send(s,&e))return 0;++s->spawned;
 }return 1;
}
int rmp_remove_familiar(rmp_state*s,unsigned i){
 if(!s||i>=RMP_FAMILIARS||s->error)return 0;rmp_familiar*f=&s->familiars[i];if(!f->active)return 1;
 rmp_event e={0};e.kind=RMP_FAMILIAR_REMOVE;e.actor=f->id;e.sub=f->sub;e.age=f->age;if(!send(s,&e))return 0;f->active=0;++s->removed;return 1;
}
static int cleanup(rmp_state*s){s->child17=0;for(unsigned i=0;i<8;i++)if(!rmp_remove_familiar(s,i))return 0;return 1;}
static int program(rmp_state*s,int sub,unsigned t,int actual){
 if(sub==15){
  if(t==0){
   if(!presentation(s,15,t,5496,59,(float[]){0},1)||!presentation(s,15,t,5512,80,(float[]){20},1)||!presentation(s,15,t,5544,77,(float[]){48,48},2))return 0;
   if(!rm_init(&s->motion,(rm_vec){96,-48},(rm_vec){0,0},0)||!rm_move_to(&s->motion,60,4,(rm_vec){192,128}))return fail(s,RMP_MOTION_FAILED);}
  if(t<60&&t%10==0){static const float q[6][5]={{6,.3f,.7f,.3f,128},{6,-.3f,.7f,.3f,128},{6,.3f,.7f,-.3f,128},{6,-.3f,-.7f,-.3f,96},{6,.3f,-.7f,-.3f,96},{6,-.3f,-.7f,.3f,96}};if(!presentation(s,15,t,5808+32*(t/10),128,q[t/10],5))return 0;}
  if(t==60)return presentation(s,15,t,6000,75,(float[]){32,48,352,128},4); /* CALL16 shares RunEcl tail */
 }else if(sub==16){
  if(t==0 && (!presentation(s,16,t,6068,81,(float[]){4},1)||!presentation(s,16,t,6116,144,(float[]){5,3},2)))return 0;
  /* The 6680 local-clock back edge is unreachable before Normal timer1260. */
  if(t==0||t==600){if(!presentation(s,16,t,t?10588:6136,62,0,0))return 0;}
  if((t==0||t==60)&&!fan(s,t))return 0;
  if((t==240||t==400)&&!burst(s,t))return 0;
  if(t==120||t==300||t==460||t==520){float x=t==120?288:t==520?192:96;if(!rm_move_to(&s->motion,50,4,(rm_vec){x,120}))return fail(s,RMP_MOTION_FAILED);}
  if(t==600&&!spawn_familiars(s,19))return 0;
  if(t==680){if(!spawn_familiars(s,20))return 0;s->child17=1;s->child17_age=0;}
  if(s->child17){if(s->child17_age%100==0 && (s->motion.world.x-s->player.x)*(s->motion.world.x-s->player.x)+(s->motion.world.y-s->player.y)*(s->motion.world.y-s->player.y)>=1024.f){float a;if(!random_angle(s,&a))return 0;rb_descriptor d=descriptor(RB_CIRCLE,1,6,32,1,2.f,a,.03490658476948738f,512);d.speed2=.8999999761581421f;if(!shoot(s,17,s->child17_age,11224,d,(rbt_program){0},s->motion.world))return 0;}++s->child17_age;}
 }else if(sub==18){
  if(t==0 && (!presentation(s,18,t,11404,59,(float[]){0},1)||!presentation(s,18,t,11420,76,0,0)||!presentation(s,18,t,11444,80,(float[]){3},1)||!presentation(s,18,t,11460,81,(float[]){16},1)))return 0;
  if(t==30&&!rm_move_to(&s->motion,60,4,(rm_vec){320,-32}))return fail(s,RMP_MOTION_FAILED);
  if(t==90)return 1; /* TERMINATE skips RunEcl tail and integration */
 }else return fail(s,RMP_UNSUPPORTED);
 return integrate(s,&s->motion,actual);
}
int rmp_boss_host(void*ctx,const rbc_event*b){
 rmp_state*s=ctx;if(!s||s->error)return 0;
 if(b->sub!=15&&b->sub!=16&&b->sub!=18)return fail(s,RMP_UNSUPPORTED);
 if(b->kind==RBC_PROGRAM_TICK)return program(s,b->sub,b->age,1);
 if(b->kind==RBC_DEATH||b->kind==RBC_TIMEOUT||b->kind==RBC_UNREGISTER)if(!cleanup(s))return 0;
 rmp_event e={0};e.kind=RMP_CONTROL;e.control=*b;e.sub=b->sub;e.age=b->age;return send(s,&e);
}
int rmp_init(rmp_state*s,int difficulty,int rank,rmp_event_fn e,rmp_random_angle_fn a,rmp_random_bounded_fn r,void*c){
 if(!s||difficulty!=1||rank<0||rank>32||!e||!a||!r)return 0;memset(s,0,sizeof*s);s->rank=rank;s->event=e;s->random_angle=a;s->random_bounded=r;s->context=c;s->player=(rb_vec){NAN,NAN};
 return rbc_init(&s->boss,0,rmp_boss_host,s);
}
int rmp_spawn(rmp_state*s,uint32_t entity){
 if(!s||s->error||!rbc_spawn(&s->boss,entity,15,0))return 0;
 if(!program(s,15,0,0))return 0;s->boss.age=1;return 1;
}
int rmp_tick_familiar(rmp_state*s,unsigned i){
 if(!s||s->error||i>=8)return 0;
 {
  rmp_familiar*f=&s->familiars[i];if(!f->active)return 1;
  if(f->age==5100){if(!rmp_remove_familiar(s,i))return 0;return 1;}
  if(f->age==100){unsigned n;if(rb_interval(10,s->rank,&f->interval)!=RB_OK||!s->random_bounded(s->context,(unsigned)f->interval,&n)||n>=(unsigned)f->interval)return fail(s,RMP_RNG_MISSING);
   f->timer=(int)n;if(!rm_orbit(&f->motion,6000,f->motion.origin,f->motion.orbit_angle,f->motion.orbit_radius,f->motion.orbit_angular_velocity,0))return fail(s,RMP_MOTION_FAILED);
  }
  if(!integrate(s,&f->motion,0))return 0;
  if(f->interval&&++f->timer>=f->interval){
   rb_descriptor d=descriptor(RB_FAN,2,f->sub==19?6:2,f->sub==19?2:1,1,1.f,f->motion.angle,.18479956686496735f,515);
   if(!shoot(s,f->sub,f->age,f->sub==19?11668:12064,d,(rbt_program){0},f->motion.world))return 0;f->timer=0;
  }
  f->motion.position.x+=f->motion.velocity.x;f->motion.position.y+=f->motion.velocity.y;f->motion.offset=s->motion.position;
  f->motion.world=(rm_vec){f->motion.position.x+f->motion.offset.x,f->motion.position.y+f->motion.offset.y};++f->age;
 }return 1;
}
int rmp_tick_familiars(rmp_state*s){for(unsigned i=0;i<8;i++)if(!rmp_tick_familiar(s,i))return 0;return 1;}
int rmp_tick(rmp_state*s,rbc_damage_fn damage,void*c,int pause){
 if(!s||s->error||!damage)return 0;if(!rbc_tick_with_damage(&s->boss,damage,c,pause))return 0;
 if(pause)return 1;return rmp_tick_familiars(s);
}

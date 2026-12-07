#include "endboss.h"
#include <math.h>
#include <string.h>
#include <limits.h>
#define PI 3.1415927410125732f
typedef struct {unsigned sub,offset;int time;unsigned op,mask,argc,target,form;float a[9];} rep_fact;
typedef struct {unsigned first,end;} rep_sub_range;
#include "normal_facts.inc"
static int fail(rep_state*s,rep_error e){s->error=e;return 0;}
static float wrap(float x){float y=fmodf(x,2.f*PI);if(y>PI)y-=2.f*PI;if(y< -PI)y+=2.f*PI;return y;}
static int send(rep_state*s,rep_event*e){s->motion=s->main.motion;if(!s->event(s->context,e))return fail(s,REP_HOST_FAILED);return 1;}
static void event_base(rep_event*e,rep_actor*a,rep_context*c,const rep_fact*f){memset(e,0,sizeof*e);e->actor=a->id;e->generation=a->generation;e->sub=c?c->sub:a->sub;e->age=a->age;e->local_clock=c?c->time:0;if(f){e->source_offset=f->offset;e->opcode=f->op;e->argc=f->argc;}e->origin=(rb_vec){a->motion.world.x,a->motion.world.y};e->hp=a->hp;e->item_drop=a->item_drop;e->score=a->score;}
static float unit(rep_state*s){float v;if(!s->random_unit(s->context,&v)||!isfinite(v)||v<0||v>1){fail(s,REP_RNG_MISSING);return 0;}return v;}
static float angle_random(rep_state*s){float v;if(!s->random_angle(s->context,&v)||!isfinite(v)||v< -PI||v>PI){fail(s,REP_RNG_MISSING);return 0;}return v;}
static float resolve(rep_state*s,rep_actor*a,rep_context*c,int id){
 if(id>=10000&&id<=10007)return(float)c->iv[id-10000];
 if(id>=10008&&id<=10015)return(float)a->iv[id-10008];
 if(id>=10016&&id<=10023)return c->fv[id-10016];
 if(id>=10024&&id<=10031)return a->fv[id-10024];
 if(id>=10036&&id<=10039)return(float)c->extra_i[id-10036];
 if(id>=10053&&id<=10056)return(float)c->call_i[id-10053];
 if(id>=10057&&id<=10060)return c->call_f[id-10057];
 if(id>=10061&&id<=10064)return(float)s->shared_i[id-10061];
 if(id>=10065&&id<=10068)return s->shared_f[id-10065];
 switch(id){
 case 10033:return unit(s);case 10040:return 1;case 10041:return(float)s->rank;
 case 10042:return a->motion.world.x;case 10043:return a->motion.world.y;
 case 10045:return s->player.x;case 10046:return s->player.y;
 case 10048:return atan2f(s->player.y-a->motion.world.y,s->player.x-a->motion.world.x);
 case 10049:return(float)s->boss.boss_timer;case 10051:return(float)a->hp;
 case 10069:return a->motion.angle;case 10070:return a->motion.angular_velocity;
 case 10071:return a->motion.speed;case 10072:return a->motion.acceleration;
 case 10073:return a->motion.orbit_radius;case 10077:return a->motion.orbit_angle;
 case 10078:return a->motion.orbit_angular_velocity;case 10082:return angle_random(s);
 case 10085:return a->motion.last_displacement.x;case 10086:return a->motion.last_displacement.y;
 case 10088:return(float)s->boss.life_threshold;
 case 10098:return(float)s->lastspell_threshold_state;
 case 10099:return(float)(s->boss.spell_id>=0?s->boss.capture_valid:s->spell_capture_state);
 case 10096:return a->linked?(float)s->main.linked_child_count:0;
 default:fail(s,REP_UNSUPPORTED);return 0;
 }
}
static float read_arg(rep_state*s,rep_actor*a,rep_context*c,const rep_fact*f,unsigned k){if(k>=f->argc){fail(s,REP_BAD_INPUT);return 0;}return f->mask&(1u<<k)?resolve(s,a,c,(int)f->a[k]):f->a[k];}
static int put(rep_state*s,rep_actor*a,rep_context*c,int id,float v){
 if(!isfinite(v))return fail(s,REP_BAD_INPUT);
 if(id>=10000&&id<=10007){c->iv[id-10000]=(int)v;return 1;}
 if(id>=10008&&id<=10015){a->iv[id-10008]=(int)v;return 1;}
 if(id>=10016&&id<=10023){c->fv[id-10016]=v;return 1;}
 if(id>=10024&&id<=10031){a->fv[id-10024]=v;return 1;}
 if(id>=10036&&id<=10039){c->extra_i[id-10036]=(int)v;return 1;}
 if(id>=10053&&id<=10056){c->call_i[id-10053]=(int)v;return 1;}
 if(id>=10057&&id<=10060){c->call_f[id-10057]=v;return 1;}
 if(id>=10061&&id<=10064){s->shared_i[id-10061]=(int)v;return 1;}
 if(id>=10065&&id<=10068){s->shared_f[id-10065]=v;return 1;}
 switch(id){case 10042:a->motion.position.x=v;return 1;case 10043:a->motion.position.y=v;return 1;case 10051:a->hp=(int)v;if(!a->id)s->boss.hp=(int)v;return 1;default:return fail(s,REP_UNSUPPORTED);}
}
static int set_sub(rep_state*s,rep_context*c,unsigned sub){if(sub>=52||!sub_ranges[sub].end)return fail(s,REP_UNSUPPORTED);c->sub=sub;c->pc=sub_ranges[sub].first;c->time=0;c->secondary=0;return 1;}
static void defaults(rep_actor*a){a->accepts_damage=a->damageable=a->collision=1;a->hitbox=(rb_vec){24,24};a->hp=1;a->score=100;a->minimum_player_distance_squared=1024.f;a->spawn_sound=7;a->transforms.transform_sound=25;a->rank_influence=rb_initial_rank();}
static void reset_shots(rep_actor*a){memset(&a->transforms,0,sizeof a->transforms);a->transforms.transform_sound=25;a->spawn_sound=7;a->rank_influence=rb_initial_rank();}
static int presentation(rep_state*s,rep_actor*a,rep_context*c,const rep_fact*f){rep_event e;event_base(&e,a,c,f);e.kind=REP_PRESENTATION;for(unsigned k=0;k<f->argc;k++)e.args[k]=read_arg(s,a,c,f,k);return !s->error&&send(s,&e);}
static int source_control(rep_state*s,rep_actor*a,rep_context*c,const rep_fact*f,rbc_event_kind k){rep_event e;event_base(&e,a,c,f);e.kind=REP_CONTROL;for(unsigned j=0;j<f->argc;j++)e.args[j]=read_arg(s,a,c,f,j);if(s->error)return 0;if(k==RBC_START_SPELL&&s->has_start){e.control=s->pending_start;s->has_start=0;}else if(k==RBC_END_SPELL&&s->has_end){e.control=s->pending_end;s->has_end=0;}else{e.control=(rbc_event){.kind=k,.entity=s->boss.entity,.sub=s->boss.sub,.age=s->boss.age,.spell_id=s->boss.spell_id};}e.control.kind=k;if(k==RBC_START_SPELL){s->source_spell_id=(int)f->a[1];e.control.spell_id=s->source_spell_id;}else{e.control.spell_id=s->source_spell_id;s->source_spell_id=-1;}return send(s,&e);}
static void detach(rep_state*s,int kill,rep_remove_reason why){for(unsigned i=0;i<REP_FAMILIARS;i++){rep_actor*f=&s->familiars[i];if(!f->active)continue;if(f->linked){f->pending_remove=1;f->pending_reason=why;if(f->inherited_offset)f->motion.offset=s->main.motion.position;f->linked=0;f->suppress_death_effects=1;f->item_drop=-2;}if(kill){f->hp=0;f->pending_remove=1;f->pending_reason=why;}}s->main.linked_child_count=0;}
int rep_remove_familiar_reason(rep_state*s,unsigned i,rep_remove_reason why){if(!s||s->error||i>=REP_FAMILIARS)return 0;rep_actor*a=&s->familiars[i];if(!a->active)return 1;rep_event e;event_base(&e,a,&a->threads[0].now,0);e.kind=REP_FAMILIAR_REMOVE;e.reason=why;if(!send(s,&e))return 0;if(a->linked&&s->main.linked_child_count)--s->main.linked_child_count;a->active=0;++s->removed;return 1;}
int rep_remove_familiar(rep_state*s,unsigned i){return rep_remove_familiar_reason(s,i,REP_REMOVE_HOST);}
static int tick_actor(rep_state*,rep_actor*,int);
static int spawn_familiar(rep_state*s,rep_actor*parent,rep_context*c,const rep_fact*f){
 if(parent->hp<=0||parent->suppress_death_effects)return 1;
 unsigned i;for(i=0;i<REP_FAMILIARS&&s->familiars[i].active;i++);if(i==REP_FAMILIARS)return fail(s,REP_CAPACITY);
 rep_actor*a=&s->familiars[i];memset(a,0,sizeof*a);defaults(a);a->id=i+1;a->generation=++s->generation;a->active=1;a->sub=(unsigned)f->a[0];
 rm_vec p={read_arg(s,parent,c,f,1),read_arg(s,parent,c,f,2)};if(f->op==91){p.x+=parent->motion.world.x;p.y+=parent->motion.world.y;}
 a->hp=(int)read_arg(s,parent,c,f,3);a->item_drop=(int)read_arg(s,parent,c,f,4);a->score=(int)read_arg(s,parent,c,f,5);
 if(!rm_init(&a->motion,p,(rm_vec){0,0},0))return fail(s,REP_MOTION_FAILED);
 a->threads[0].active=1;a->threads[0].now=*c;memset(a->threads[0].now.interpolation,0,sizeof a->threads[0].now.interpolation);if(!set_sub(s,&a->threads[0].now,a->sub))return 0;
 /* Allocate host identity before synchronous ECL: the source already owns an
    enemy slot when those initial presentation/shot operations execute. */
 rep_event e;event_base(&e,a,c,f);e.kind=REP_FAMILIAR_SPAWN;e.sub=a->sub;e.age=0;e.hp=a->hp;e.item_drop=a->item_drop;e.score=a->score;e.args[0]=(float)a->hp;e.args[1]=(float)a->item_drop;e.args[2]=(float)a->score;e.args[3]=(float)a->sub;e.args[4]=a->hitbox.x;e.args[5]=a->hitbox.y;e.argc=6;
 if(!send(s,&e))return 0;if(!a->active)return 1;++s->spawned;
 /* SpawnEnemy2 copies variables 0x78 bytes, not interpolation or time. */
 if(tick_actor(s,a,0)!=1)return fail(s,REP_UNSUPPORTED);
 a->collision=0;a->linked=1;a->youkai_aligned=s->player_youkaimode;
 if(f->op==92){a->inherited_offset=1;a->motion.offset=parent->motion.position;a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};}
 ++s->main.linked_child_count;event_base(&e,a,&a->threads[0].now,f);e.kind=REP_FAMILIAR_READY;e.sub=a->sub;return send(s,&e);
}
static int shoot(rep_state*s,rep_actor*a,rep_context*c,const rep_fact*f){
 if(a->hp<=0)return 1;float dx=a->motion.world.x-s->player.x,dy=a->motion.world.y-s->player.y;if(a->minimum_player_distance_squared>0&&dx*dx+dy*dy<a->minimum_player_distance_squared)return 1;
 rep_event e;event_base(&e,a,c,f);e.kind=REP_SHOT;
 rb_descriptor*d=&e.shot;d->mode=(rb_mode)(f->op-96);d->type=(int)read_arg(s,a,c,f,0);d->count1=(int)read_arg(s,a,c,f,2);d->count2=(int)read_arg(s,a,c,f,3);d->angle=read_arg(s,a,c,f,6);d->speed1=read_arg(s,a,c,f,4);d->angle_step=read_arg(s,a,c,f,7);d->speed2=read_arg(s,a,c,f,5);d->flags=(unsigned)f->a[8];d->color=(int)read_arg(s,a,c,f,1);d->spawn_sound=a->spawn_sound;
 e.transforms=a->transforms;e.origin.x+=a->shoot_offset.x;e.origin.y+=a->shoot_offset.y;
 if(s->error)return 0;if(rb_apply_rank(d,&a->rank_influence,s->rank,s->source_spell_id>=0)!=RB_OK)return fail(s,REP_BAD_INPUT);
 if(!send(s,&e))return 0;++s->shots;return 1;
}
static int random_move(rep_state*s,rep_actor*a,int duration,unsigned easing,float speed){
 float angle;if(s->player.x<a->motion.position.x)angle=wrap(unit(s)*(PI/2.f)+2.356194496154785f);else angle=unit(s)*(PI/2.f)-.7853981852531433f;
 if(a->motion.position.x<a->bounds[0]+96.f){if(angle>PI/2.f)angle=PI-angle;else if(angle< -PI/2.f)angle=-PI-angle;}
 if(a->motion.position.x>a->bounds[2]-96.f){if(angle<PI/2.f&&angle>=0)angle=PI-a->motion.angle;else if(angle> -PI/2.f&&angle<=0)angle=-PI-angle;}
 if(a->motion.position.y<a->bounds[1]+48.f&&angle<0)angle=-angle;
 if(a->motion.position.y>a->bounds[3]-48.f&&angle>0)angle=-angle;
 return !s->error&&(rm_move_direction(&a->motion,duration,easing,angle,speed)||fail(s,REP_MOTION_FAILED));
}
static int interpolation_tail(rep_state*s,rep_actor*a,rep_context*c){
 if(a->hp<=0)return 1;rm_vec saved=a->motion.position;int restore=0;
 for(unsigned j=0;j<8;j++){rep_interpolation*p=&c->interpolation[j];if(!p->active)continue;if(++p->timer>p->duration)p->timer=p->duration;float t=(float)p->timer/(float)p->duration;
 if(p->curve!=7||p->easing!=0)return fail(s,REP_UNSUPPORTED);
 float w0=(t-1.f)*(t-1.f)*(2.f*t+1.f),w1=t*t*(3.f-2.f*t),w2=(1.f-t)*(1.f-t)*t,w3=(t-1.f)*t*t;
 float v=w0*p->p[0]+w1*p->p[1]+w2*p->p[2]+w3*p->p[3];if(!put(s,a,c,p->variable,v))return 0;if(p->timer>=p->duration)p->active=0;if(p->variable==10042||p->variable==10043)restore=1;
 }
 if(restore){a->motion.velocity=(rm_vec){a->motion.position.x-saved.x,a->motion.position.y-saved.y};a->motion.angle=atan2f(a->motion.velocity.y,a->motion.velocity.x);a->motion.position=saved;}
 return 1;
}
static int run_thread(rep_state*s,rep_actor*a,unsigned slot){
 rep_thread*t=&a->threads[slot];unsigned budget=10000;
 while(t->active){
  rep_context*c=&t->now;
  if(c->secondary>0){--c->secondary;goto held;}
  if(c->pc>=sub_ranges[c->sub].end)break; /* source sentinel never matches */
  const rep_fact*f=&facts[c->pc];if(c->time!=f->time)break;
  if(a->linked&&!(f->form&(a->youkai_aligned?64u:32u))){++c->pc;continue;}
  if(!budget--)return fail(s,REP_UNSUPPORTED);
  s->error_offset=f->offset;s->error_opcode=f->op;
  a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
  unsigned next=c->pc+1;float x,y,z;int n;
#define A(k) read_arg(s,a,c,f,(k))
#define W(v) put(s,a,c,(int)f->a[0],(v))
  switch(f->op){
  case 0:break; /* attested default-dispatch no-op */
  case 1:
   a->active=0;return 2; /* TERMINATE skips all RunEcl tails */
  case 2:c->secondary=(int)A(0);break;
  case 4:c->time=(int)f->a[0];next=f->target;break;
  case 5:n=(int)A(2)-1;if(!put(s,a,c,(int)f->a[2],(float)n))return 0;if(n>0){c->time=(int)f->a[0];next=f->target;}break;
  case 6:x=A(1);if(!W((float)(int)x))return 0;break;
  case 7:x=A(1);if(!W(x))return 0;break;
  case 9:{unsigned u;if(!s->random_u16(s->context,&u)||u>65535)return fail(s,REP_RNG_MISSING);x=A(1)*(u&1?1.f:-1.f);if(!W(x))return 0;break;}
  case 15:x=A(1);y=A(0);if(!W(y+x))return 0;break;
  case 16:x=A(1);y=A(0);if(!W(y-x))return 0;break;
  case 17:x=A(1);y=A(0);if(!W(y*x))return 0;break;
  case 18:x=A(1);y=A(0);if(x==0||!W(y/x))return fail(s,REP_BAD_INPUT);break;
  case 24:x=A(1);y=A(2);if((int)y==0||!W((float)((int)x%(int)y)))return fail(s,REP_BAD_INPUT);break;
  case 25:x=A(1);y=A(2);if(!W(x+y))return 0;break;
  case 26:x=A(1);y=A(2);if(!W(x-y))return 0;break;
  case 27:x=A(1);y=A(2);if(!W(x*y))return 0;break;
  case 28:x=A(1);y=A(2);if(y==0||!W(x/y))return fail(s,REP_BAD_INPUT);break;
  case 30:x=A(0);if(!W((float)((int)x+1)))return 0;break;
  case 36:{unsigned j;for(j=0;j<8;j++)if(!c->interpolation[j].active||c->interpolation[j].variable==(int)f->a[0])break;if(j==8)return fail(s,REP_CAPACITY);rep_interpolation*p=&c->interpolation[j];p->active=1;p->variable=(int)f->a[0];p->timer=0;p->duration=(int)A(1);p->curve=(int)A(2);p->easing=(int)A(3);for(unsigned k=0;k<4;k++)p->p[k]=A(k+4);if(p->duration<=0||p->curve!=7||p->easing!=0)return fail(s,REP_UNSUPPORTED);break;}
  case 37:x=A(0);if(!W(wrap(x)))return 0;break;
  case 38:x=A(2);y=A(3);if(!put(s,a,c,(int)f->a[0],cosf(x)*y)||!put(s,a,c,(int)f->a[1],sinf(x)*y))return 0;break;
  case 40:case 42:case 50:case 51:
   x=A(0);y=A(1);n=f->op==40?(int)x==(int)y:f->op==42?(int)x!=(int)y:f->op==50?(int)x>=(int)y:x>=y;
   if(n){c->time=(int)f->a[2];next=f->target;}break;
  case 52:
   /* RBC owns the phase handoff at main37 local132. Execute preceding
      source side effects once, then RBC_ENTER48 dispatches its first tick. */
   if(!a->id&&c->sub==37&&(unsigned)f->a[0]==48){c->pc=next;return 1;}
   if(t->depth>=REP_STACK)return fail(s,REP_CAPACITY);c->pc=next;t->stack[t->depth++]=*c;
   if(!set_sub(s,c,(unsigned)f->a[0]))return 0;memcpy(c->call_i,s->shared_i,sizeof c->call_i);memcpy(c->call_f,s->shared_f,sizeof c->call_f);continue;
  case 53:
   if(!t->depth){if(!slot)return fail(s,REP_UNSUPPORTED);t->active=0;return 1;}
   *c=t->stack[--t->depth];continue;
  case 63:x=A(0);y=A(1);a->motion.position=(rm_vec){x,y};break;
  case 64:n=(int)A(0);x=A(1);y=A(2);z=A(3);if(!rm_move_to(&a->motion,n,(unsigned)x,(rm_vec){y,z}))return fail(s,REP_MOTION_FAILED);break;
  case 66:n=(int)A(0);x=A(1);y=A(2);z=A(3);if(!rm_move_direction(&a->motion,n,(unsigned)x,y,z))return fail(s,REP_MOTION_FAILED);break;
  case 67:n=(int)A(0);x=A(1);y=A(2);if(!random_move(s,a,n,(unsigned)x,y))return 0;break;
  case 73:n=(int)A(0);x=A(1);y=A(2);z=A(3);if(!rm_orbit(&a->motion,n,a->motion.position,x,0,y,z))return fail(s,REP_MOTION_FAILED);break;
  case 74:n=(int)A(0);x=A(1);y=A(2);if(!rm_orbit(&a->motion,n,a->motion.origin,a->motion.orbit_angle,a->motion.orbit_radius,x,y))return fail(s,REP_MOTION_FAILED);break;
  case 75:for(unsigned j=0;j<4;j++)a->bounds[j]=A(j);a->clamp=1;break;
  case 77:a->hitbox=(rb_vec){A(0),A(1)};if(!presentation(s,a,c,f))return 0;break;
  case 79:case 80:case 81:{n=(int)A(0);if(f->op==79){a->accepts_damage=!(n&1);a->collision=!(n&2);a->damageable=!(n&4);a->no_sprite=!!(n&8);a->allow_offscreen=!!(n&16);a->no_death=!!(n&32);}else{int enable=f->op==81;if(n&1)a->accepts_damage=enable;if(n&2)a->collision=enable;if(n&4)a->damageable=enable;if(n&8)a->no_sprite=!enable;if(n&16)a->allow_offscreen=!enable;if(n&32)a->no_death=!enable;}if(!a->id)s->boss.damageable=a->damageable;if(!presentation(s,a,c,f))return 0;break;}
  case 83:a->form_effect=(int)A(0);if(!presentation(s,a,c,f))return 0;break;
  case 90:case 91:case 92:if(!spawn_familiar(s,a,c,f))return 0;break;
  case 95:for(unsigned j=0;j<REP_FAMILIARS;j++){rep_actor*q=&s->familiars[j];if(q->active&&!q->no_death){q->hp=0;q->pending_remove=1;q->pending_reason=REP_REMOVE_KILL_ALL;if(q->linked&&s->main.linked_child_count)--s->main.linked_child_count;q->linked=0;}}if(!presentation(s,a,c,f))return 0;break;
  case 96:case 97:case 98:case 99:case 104:if(!shoot(s,a,c,f))return 0;break;
  case 105:if((int)A(0)!=0)return fail(s,REP_UNSUPPORTED);break; /* reached instructions explicitly disable interval */
  case 110:a->shoot_offset=(rb_vec){A(0),A(1)};break;
  case 111:n=(int)A(0);if(n<0||n>=18)return fail(s,REP_BAD_INPUT);a->transforms.records[n]=(rbt_record){.kind=(unsigned)A(1),.allow_while_active=(int)A(2),.duration=(int)A(3),.repeat=(int)A(4),.a=A(5),.b=A(6)};break;
  case 113:n=(int)A(0);if(n>=0)a->spawn_sound=n;a->transforms.transform_sound=(int)A(1);break;
  case 122:if(!source_control(s,a,c,f,RBC_START_SPELL))return 0;break;
  case 123:if(!source_control(s,a,c,f,RBC_END_SPELL))return 0;break;
  /* Boss control is owned by RBC. These source executions also refresh fields
     when reached on a local-clock back edge, never fabricate a transition. */
  case 126:if((int)A(0)!=26||(int)A(1)!=1)return fail(s,REP_UNSUPPORTED);break;
  case 127:if(a->id||((int)A(0)!=0&&(int)A(0)!=-1))return fail(s,REP_UNSUPPORTED);if((int)A(0)>=0)a->minimum_player_distance_squared=0;break;
  case 129:if(a->id)return fail(s,REP_UNSUPPORTED);s->boss.death_mode=(int)A(0);break;
  case 130:if(a->id)return fail(s,REP_UNSUPPORTED);s->boss.death_target=(int)A(0);break;
  case 131:if(a->id)return fail(s,REP_UNSUPPORTED);a->hp=s->boss.hp=(int)A(0);break;
  case 132:if(a->id)return fail(s,REP_UNSUPPORTED);s->boss.boss_timer=(unsigned)A(0);break;
  case 133:if(a->id||(int)A(0)!=0)return fail(s,REP_UNSUPPORTED);s->boss.life_threshold=(int)A(1);s->boss.life_target=(int)A(2);break;
  case 134:if(a->id)return fail(s,REP_UNSUPPORTED);s->boss.timer_limit=(int)A(0);s->boss.timer_target=(int)A(1);s->boss.boss_timer=0;break;
  case 135:{n=(int)A(0);int sub=(int)A(1);if(n!=0)return fail(s,REP_UNSUPPORTED);rep_thread*q=&a->threads[1];memset(q,0,sizeof*q);if(sub>=0){q->active=1;q->now=*c;memset(q->now.interpolation,0,sizeof q->now.interpolation);if(!set_sub(s,&q->now,(unsigned)sub))return 0;}break;}
  case 153:if(a->id)return fail(s,REP_UNSUPPORTED);s->boss.timer_target=s->boss.death_target;s->boss.boss_timer=0;break;
  case 173:s->pause_timer=(int)A(0);if(!presentation(s,a,c,f))return 0;break;
  case 176:s->pause_timer=1;s->stage_time_stop=1;if(!presentation(s,a,c,f))return 0;break;
  case 160:a->damage_reduction=(int)A(0);if(!a->id)s->boss.damage_reduction=a->damage_reduction;break;
  case 54:case 59:case 62:case 124:case 128:case 139:case 140:case 144:case 148:case 158:case 174:case 184:
   if(!presentation(s,a,c,f))return 0;break;
  default:return fail(s,REP_UNSUPPORTED);
  }
#undef W
#undef A
  if(s->error)return 0;c->pc=next;
  /* SET_SECONDARY_TIME is consumed at the next redispatch in this SAME run.
     It holds the ECL clock, yet interpolation and movement still tick. */
  if(c->secondary>0){--c->secondary;goto held;}
 }
 if(t->active){if(!interpolation_tail(s,a,&t->now))return 0;++t->now.time;}
 return 1;
held:
 return interpolation_tail(s,a,&t->now);
}
static int tick_actor(rep_state*s,rep_actor*a,int integrate){
 if(!a->active)return 1;
 for(unsigned slot=0;slot<REP_CONTEXTS;slot++)if(a->threads[slot].active){int r=run_thread(s,a,slot);if(!r)return 0;if(r==2)return 2;}
 if(!rm_tick(&a->motion,1))return fail(s,REP_MOTION_FAILED);
 if(integrate){
  if(a->clamp){if(a->motion.position.x<a->bounds[0])a->motion.position.x=a->bounds[0];if(a->motion.position.x>a->bounds[2])a->motion.position.x=a->bounds[2];if(a->motion.position.y<a->bounds[1])a->motion.position.y=a->bounds[1];if(a->motion.position.y>a->bounds[3])a->motion.position.y=a->bounds[3];}
  a->motion.last_displacement=(rm_vec){a->motion.position.x-a->motion.previous.x,a->motion.position.y-a->motion.previous.y};a->motion.previous=a->motion.position;
  a->motion.position.x+=a->motion.velocity.x;a->motion.position.y+=a->motion.velocity.y;
  if(a->clamp){if(a->motion.position.x<a->bounds[0])a->motion.position.x=a->bounds[0];if(a->motion.position.x>a->bounds[2])a->motion.position.x=a->bounds[2];if(a->motion.position.y<a->bounds[1])a->motion.position.y=a->bounds[1];if(a->motion.position.y>a->bounds[3])a->motion.position.y=a->bounds[3];}
  if(a->inherited_offset&&a->linked)a->motion.offset=s->main.motion.position;
  a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
 }
 ++a->age;return 1;
}
int rep_boss_host(void*ctx,const rbc_event*b){
 rep_state*s=ctx;if(!s||s->error||!b)return 0;
 if(b->kind==RBC_START_SPELL){s->pending_start=*b;s->has_start=1;return 1;}
 if(b->kind==RBC_END_SPELL){if(b->spell_id>=0)s->spell_capture_state=s->boss.capture_valid;s->pending_end=*b;s->has_end=1;return 1;}
 if(b->kind==RBC_LIFE_TRANSITION||b->kind==RBC_TIMEOUT||b->kind==RBC_DEATH){
  detach(s,b->kind!=RBC_DEATH,b->kind==RBC_LIFE_TRANSITION?REP_REMOVE_LIFE:b->kind==RBC_TIMEOUT?REP_REMOVE_TIMEOUT:REP_REMOVE_DEATH);
  memset(&s->main.threads[1],0,sizeof s->main.threads[1]);s->main.threads[0].depth=0;reset_shots(&s->main);
 }
 if(b->kind==RBC_ENTER){
  if(b->sub!=25&&b->sub!=26&&b->sub!=33&&b->sub!=38&&b->sub!=44&&b->sub!=50&&b->sub!=37&&b->sub!=48&&b->sub!=51)return fail(s,REP_UNSUPPORTED);
  s->main.active=1;s->main.sub=(unsigned)b->sub;s->main.hp=b->hp;s->main.threads[0].active=1;
  if(!set_sub(s,&s->main.threads[0].now,(unsigned)b->sub))return 0;
 }
 if(b->kind==RBC_PROGRAM_TICK){s->main.hp=s->boss.hp;int r=tick_actor(s,&s->main,1);s->motion=s->main.motion;return r==1;}
 rep_event e;event_base(&e,&s->main,&s->main.threads[0].now,0);e.kind=REP_CONTROL;e.control=*b;return send(s,&e);
}
int rep_init(rep_state*s,int difficulty,int rank,rep_event_fn event,rep_random_angle_fn angle,rep_random_bounded_fn bounded,rep_random_unit_fn random_unit,rep_random_u16_fn random_u16,void*ctx){
 if(!s||difficulty!=1||rank<0||rank>32||!event||!angle||!bounded||!random_unit||!random_u16)return 0;
 memset(s,0,sizeof*s);s->rank=rank;s->source_spell_id=-1;s->event=event;s->random_angle=angle;s->random_bounded=bounded;s->random_unit=random_unit;s->random_u16=random_u16;s->context=ctx;s->player=(rb_vec){NAN,NAN};defaults(&s->main);
 if(!rm_init(&s->main.motion,(rm_vec){0,0},(rm_vec){0,0},0))return 0;return rbc_init(&s->boss,0,rep_boss_host,s);
}
int rep_spawn(rep_state*s,uint32_t entity){if(!s||s->error||!isfinite(s->player.x)||!isfinite(s->player.y)||!rbc_spawn(&s->boss,entity,25,0))return 0;if(tick_actor(s,&s->main,0)!=1)return 0;s->motion=s->main.motion;s->boss.age=1;return 1;}
int rep_tick_familiar(rep_state*s,unsigned i){
 if(!s||s->error||i>=REP_FAMILIARS)return 0;rep_actor*a=&s->familiars[i];if(!a->active)return 1;
 if(a->suppress_death_effects){a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};return rep_remove_familiar_reason(s,i,a->pending_reason);}
 if(a->linked)a->youkai_aligned=s->player_youkaimode;
 int r=tick_actor(s,a,1);if(!r)return 0;if(r==2){a->active=1;return rep_remove_familiar_reason(s,i,REP_REMOVE_SCRIPT);}
 if(a->hp<=0&&!a->no_death)return rep_remove_familiar_reason(s,i,a->pending_remove?a->pending_reason:REP_REMOVE_HOST);
 return 1;
}
int rep_finish_familiar(rep_state*s,unsigned i){if(!s||s->error||i>=REP_FAMILIARS)return 0;rep_actor*a=&s->familiars[i];if(!a->active)return 1;if(a->hp<=0&&!a->no_death)return rep_remove_familiar_reason(s,i,a->pending_remove?a->pending_reason:REP_REMOVE_HOST);if(a->damage_reduction>0)--a->damage_reduction;return 1;}
int rep_tick_visual(rep_state*s){if(!s||s->error||s->boss.active)return 0;if(!s->main.active)return 1;if(s->main.hp<=0&&!s->main.no_death){s->main.active=0;return 1;}if(s->main.sub!=50&&s->main.sub!=51)return fail(s,REP_UNSUPPORTED);int r=tick_actor(s,&s->main,1);s->motion=s->main.motion;return r!=0;}
int rep_tick(rep_state*s,rbc_damage_fn damage,void*ctx,int pause){if(!s||s->error||!damage)return 0;if(!rbc_tick_with_damage(&s->boss,damage,ctx,pause))return 0;if(pause)return 1;for(unsigned i=0;i<REP_FAMILIARS;i++)if(!rep_tick_familiar(s,i)||!rep_finish_familiar(s,i))return 0;return 1;}

int rep_spawn_lastspell(rep_state*s,uint32_t entity,int threshold){
 if(!s||s->error||(threshold!=0&&threshold!=2))return 0;
 s->lastspell_threshold_state=threshold;
 if(threshold){
  memset(&s->main,0,sizeof s->main);defaults(&s->main);
  s->main.item_drop=-2;s->main.score=100000;
  if(!rm_init(&s->main.motion,(rm_vec){192,128},(rm_vec){0,0},0))return 0;
 }
 if(!rbc_spawn(&s->boss,entity,37,threshold))return 0;
 if(!threshold)return 1; /* proven source branch terminates without registering */
 if(tick_actor(s,&s->main,0)!=1)return 0;
 s->motion=s->main.motion;s->boss.age=1;return 1;
}

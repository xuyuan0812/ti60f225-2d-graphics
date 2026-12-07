#include "lastword.h"
#include "laser_alias.h"
#include <math.h>
#include <string.h>
#include <limits.h>
#define PI 3.1415927410125732f
#ifdef LWPACK_OWNED_BOARD3
#ifndef LASTWORD_BOARD3_PROFILE
#error Owned codec is restricted to the existing three-profile target
#endif
#include "lwpack_owned.h"
#else
#include "facts_lastword.inc"
#endif
#include "facts_stage1_practice.inc"
static float raw_float(uint32_t raw){float value;memcpy(&value,&raw,4);return value;}
static double V(const rwp_fact*f,unsigned k){return f->types[k]=='f'?(double)raw_float(f->raw[k]):(double)(int32_t)f->raw[k];}
const rwp_challenge_info*rwp_challenge(int id){
 for(unsigned i=0;i<sizeof practice_s1_catalog/sizeof *practice_s1_catalog;i++)if(practice_s1_catalog[i].current_spell==id)return &practice_s1_catalog[i];
#ifdef LWPACK_OWNED_BOARD3
 return lwpack_board3_challenge(id);
#elif defined(LASTWORD_BOARD3_PROFILE)
 for(unsigned i=0;i<sizeof catalog/sizeof *catalog;i++)if(catalog[i].current_spell==id)return &catalog[i];return 0;
#else
 return id>=205&&id<=221?&catalog[id-205]:0;
#endif
}
size_t rwp_memory_bytes(void){return sizeof(rwp_state)+sizeof(rwbt_pool);}
size_t rwp_fact_bytes(void){
#ifdef LWPACK_OWNED_BOARD3
 return lwpack_inventory_structural_bytes()+PRACTICE_S1_FACT_BYTES;
#else
 return sizeof catalog+FACT_BYTES+PRACTICE_S1_FACT_BYTES;
#endif
}

static int fail(rwp_state*s,rwp_error e){s->error=e;return 0;}
static float wrap(float x){float y=fmodf(x,2.f*PI);if(y>PI)y-=2.f*PI;if(y< -PI)y+=2.f*PI;return y;}
static int send(rwp_state*s,rwp_event*e){if(!s->event(s->context,e))return fail(s,RWP_HOST_FAILED);return 1;}
static void event_base(rwp_event*e,rwp_actor*a,rwp_context*c,const rwp_fact*f){memset(e,0,sizeof*e);e->actor=a->id;e->generation=a->generation;e->sub=c?c->sub:a->sub;e->age=a->age;e->local_clock=c?c->time:0;if(f){e->source_offset=f->offset;e->opcode=f->op;e->argc=f->argc;memcpy(e->raw_args,f->raw,sizeof f->raw);memcpy(e->operand_types,f->types,sizeof f->types);}e->origin=(rb_vec){a->motion.world.x,a->motion.world.y};e->hp=a->hp;e->item_drop=a->item_drop;e->score=a->score;e->point_drop_count=a->point_drop_count;e->power_drop_count=a->power_drop_count;}
static float unit(rwp_state*s){float v;if(!s->random_unit(s->context,&v)||!isfinite(v)||v<0||v>1){fail(s,RWP_RNG_MISSING);return 0;}return v;}
static float angle_random(rwp_state*s){float v;if(!s->random_angle(s->context,&v)||!isfinite(v)||v< -PI||v>PI){fail(s,RWP_RNG_MISSING);return 0;}return v;}
static float resolve(rwp_state*s,rwp_actor*a,rwp_context*c,int id){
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
 case 10049:return(float)a->control.boss_timer;case 10051:return(float)a->hp;
 case 10069:return a->motion.angle;case 10070:return a->motion.angular_velocity;
 case 10071:return a->motion.speed;case 10072:return a->motion.acceleration;
 case 10073:return a->motion.orbit_radius;case 10077:return a->motion.orbit_angle;
 case 10078:return a->motion.orbit_angular_velocity;case 10082:return angle_random(s);
 case 10074:return a->motion.origin.x;case 10075:return a->motion.origin.y;case 10097:return (float)s->player_youkaimode;case 10079:return a->motion.delta.x;case 10080:return a->motion.delta.y;
 case 10085:return a->motion.last_displacement.x;case 10086:return a->motion.last_displacement.y;
 case 10088:return(float)a->life_threshold[0];case 10089:return(float)a->life_threshold[1];
 case 10094:return c->extra_f[0];case 10095:return c->extra_f[1];
 case 10035:{unsigned hi,lo;if(!s->random_u16(s->context,&hi)||!s->random_u16(s->context,&lo)||hi>65535||lo>65535){fail(s,RWP_RNG_MISSING);return 0;}return(float)((double)((hi<<16)|lo)*0x1p-31-1.0);}
 case 10050:return hypotf(s->player.x-a->motion.world.x,s->player.y-a->motion.world.y);
 case 10098:if(s->lastspell_query&&!s->lastspell_query(s->lastspell_context,&s->lastspell_gate)){fail(s,RWP_HOST_FAILED);return 0;}if(s->lastspell_gate!=0&&s->lastspell_gate!=2){fail(s,RWP_BAD_INPUT);return 0;}return(float)s->lastspell_gate;
 case 10100:return(float)s->spell_timer_frames;
 case 10099:if(s->capture_state<0){fail(s,RWP_BAD_INPUT);return 0;}return(float)s->capture_state;
 case 10096:return a->linked?(float)s->actors[a->parent].linked_child_count:0;
 default:fail(s,RWP_UNSUPPORTED);return 0;
 }
}
static float read_arg(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f,unsigned k){if(k>=f->argc){fail(s,RWP_BAD_INPUT);return 0;}if(!strchr("fSsuit oNUC",f->types[k])||f->types[k]==' ')return fail(s,RWP_UNSUPPORTED);float v=V(f,k);if(!isfinite(v))return fail(s,RWP_BAD_INPUT);if(f->mask&(1u<<k)){if(v<10000||v>10100||truncf(v)!=v)return fail(s,RWP_UNSUPPORTED);v=resolve(s,a,c,(int)v);}if(!isfinite(v))return fail(s,RWP_BAD_INPUT);return v;}
/* Integer channel never round-trips packed words through binary32. */
static int32_t read_integer(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f,unsigned k){
 if(k>=f->argc||f->types[k]=='f'){fail(s,RWP_BAD_INPUT);return 0;}
 if(!(f->mask&(1u<<k)))return ((int32_t)f->raw[k]);
 int id=((int32_t)f->raw[k]);
 if(id>=10000&&id<=10007)return c->iv[id-10000];
 if(id>=10008&&id<=10015)return a->iv[id-10008];
 if(id>=10036&&id<=10039)return c->extra_i[id-10036];
 if(id>=10053&&id<=10056)return c->call_i[id-10053];
 if(id>=10061&&id<=10064)return s->shared_i[id-10061];
 switch(id){case 10040:return 1;case 10041:return s->rank;case 10049:return (int32_t)a->control.boss_timer;case 10051:return a->hp;case 10088:case 10089:case 10090:case 10091:return a->life_threshold[id-10088];case 10097:return s->player_youkaimode;case 10099:return s->capture_state;case 10100:return s->spell_timer_frames;}
 if(id==10032){unsigned hi,lo;if(!s->random_u16(s->context,&hi)||!s->random_u16(s->context,&lo)||hi>65535||lo>65535){fail(s,RWP_RNG_MISSING);return 0;}return (int32_t)(((hi<<16)|lo)&0x7fffffffu);}
 float v=resolve(s,a,c,id);if(!isfinite(v)||(double)v<INT_MIN||(double)v>INT_MAX){fail(s,RWP_BAD_INPUT);return 0;}return (int32_t)v;
}
static int event_arguments(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f,rwp_event*e){
 for(unsigned k=0;k<f->argc;k++){if(f->types[k]=='f')e->args[k]=read_arg(s,a,c,f,k);else {e->integer_args[k]=read_integer(s,a,c,f,k);e->args[k]=(float)e->integer_args[k];}}return !s->error;
}
static int put(rwp_state*s,rwp_actor*a,rwp_context*c,int id,float v){
 if(!isfinite(v))return fail(s,RWP_BAD_INPUT);
 if((id<10016||(id>=10036&&id<=10039)||(id>=10053&&id<=10056)||(id>=10061&&id<=10064)||id==10051)&&((double)v<INT_MIN||(double)v>INT_MAX))return fail(s,RWP_BAD_INPUT);
 if(id>=10000&&id<=10007){c->iv[id-10000]=(int)v;return 1;}
 if(id>=10008&&id<=10015){a->iv[id-10008]=(int)v;return 1;}
 if(id>=10016&&id<=10023){c->fv[id-10016]=v;return 1;}
 if(id>=10024&&id<=10031){a->fv[id-10024]=v;return 1;}
 if(id>=10036&&id<=10039){c->extra_i[id-10036]=(int)v;return 1;}
 if(id>=10053&&id<=10056){c->call_i[id-10053]=(int)v;return 1;}
 if(id>=10057&&id<=10060){c->call_f[id-10057]=v;return 1;}
 if(id>=10061&&id<=10064){s->shared_i[id-10061]=(int)v;return 1;}
 if(id>=10065&&id<=10068){s->shared_f[id-10065]=v;return 1;}
 switch(id){case 10069:a->motion.angle=v;return 1;case 10070:a->motion.angular_velocity=v;return 1;case 10071:a->motion.speed=v;return 1;case 10072:a->motion.acceleration=v;return 1;case 10073:a->motion.orbit_radius=v;return 1;case 10074:a->motion.origin.x=v;return 1;case 10075:a->motion.origin.y=v;return 1;case 10077:a->motion.orbit_angle=v;return 1;case 10078:a->motion.orbit_angular_velocity=v;return 1;case 10079:a->motion.delta.x=v;return 1;case 10080:a->motion.delta.y=v;return 1;case 10094:c->extra_f[0]=v;return 1;case 10095:c->extra_f[1]=v;return 1;case 10042:a->motion.position.x=v;return 1;case 10043:a->motion.position.y=v;return 1;case 10051:a->hp=(int)v;a->control.hp=(int)v;return 1;default:return fail(s,RWP_UNSUPPORTED);}
}
static int put_integer(rwp_state*s,rwp_actor*a,rwp_context*c,int id,int32_t v){
 if(id>=10000&&id<=10007){c->iv[id-10000]=v;return 1;}if(id>=10008&&id<=10015){a->iv[id-10008]=v;return 1;}if(id>=10036&&id<=10039){c->extra_i[id-10036]=v;return 1;}if(id>=10053&&id<=10056){c->call_i[id-10053]=v;return 1;}if(id>=10061&&id<=10064){s->shared_i[id-10061]=v;return 1;}if(id==10051){a->hp=a->control.hp=v;return 1;}return fail(s,RWP_UNSUPPORTED);
}
static int set_sub(rwp_state*s,rwp_context*c,unsigned sub){if(sub>=s->sub_count||s->sub_ranges[sub].first>=s->sub_ranges[sub].end)return fail(s,RWP_UNSUPPORTED);c->sub=sub;c->pc=s->sub_ranges[sub].first;c->time=0;c->secondary=0;c->time_fraction=c->secondary_fraction=0;s->visited_subs[sub]=1;return 1;}
static void defaults(rwp_actor*a){rl_slots_init(&a->laser_slots);a->accepts_damage=a->damageable=a->collision=1;a->hitbox=(rb_vec){24,24};a->hp=1;a->score=100;a->boss_slot=-1;a->control.death_target=a->control.timer_target=a->control.timer_limit=-1;for(unsigned i=0;i<4;i++){a->life_threshold[i]=a->life_target[i]=-1;}for(unsigned i=0;i<8;i++)a->subroutine[i]=0;a->pending_slot=-1;for(unsigned k=0;k<RWP_CONTEXTS;k++)a->threads[k].now.repeating_ex=-1;a->minimum_player_distance_squared=1024.f;a->spawn_sound=7;a->transforms.transform_sound=25;a->rank_influence=rb_initial_rank();}
static void reset_shots(rwp_actor*a){a->shooter.interval=0;memset(&a->transforms,0,sizeof a->transforms);a->transforms.transform_sound=25;a->spawn_sound=7;a->rank_influence=rb_initial_rank();}
static int presentation(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f){rwp_event e;event_base(&e,a,c,f);e.kind=RWP_PRESENTATION;return event_arguments(s,a,c,f,&e)&&send(s,&e);}
static int source_control(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f,rbc_event_kind k){
 rwp_event e;event_base(&e,a,c,f);e.kind=RWP_CONTROL;e.control=(rbc_event){.kind=k,.entity=a->id,.sub=c->sub,.age=a->age};if(!event_arguments(s,a,c,f,&e))return 0;
 if(k==RBC_START_SPELL){
  if((int)V(f,1)!=s->current_spell)return fail(s,RWP_UNSUPPORTED);
  s->spell_starts++;s->bonus_updates_disabled=0;s->spell_score_limit=(int32_t)f->raw[2];a->rank_influence=rb_initial_rank();s->source_spell_id=(int)V(f,1);e.control.spell_id=s->source_spell_id;
  return send(s,&e);
 }
 e.control.spell_id=s->source_spell_id;
 if(s->source_spell_id>=0){s->spell_ends++;s->outcome=s->capture_state&&!s->failure_pending?RWP_OUTCOME_CAPTURED:RWP_OUTCOME_FAILED;}
 s->source_spell_id=-1;s->night_blindness_alpha=0;
 if(s->death_dissolve_mode)s->death_dissolve_mode=s->outcome==RWP_OUTCOME_CAPTURED?2:0;
 /* Reward accounting sees the survival flag; source clears it at EndSpell tail. */
 if(!send(s,&e))return 0;s->bonus_updates_disabled=0;a->timeout_spell=0;return 1;
}
static int detach(rwp_state*s,rwp_actor*parent,rwp_remove_reason why){
 for(unsigned i=0;i<RWP_ACTORS;i++){rwp_actor*a=&s->actors[i];if(a->active&&a->linked&&a->parent==parent->id&&a->parent_generation==parent->generation){a->linked=0;a->suppress_death_effects=1;a->pending_reason=why;a->item_drop=-2;if(a->inherited_offset)a->motion.offset=parent->motion.position;}}
 parent->linked_child_count=0;return 1;
}
int rwp_remove(rwp_state*s,unsigned i,rwp_remove_reason why){
 if(!s||s->error||i>=RWP_ACTORS)return 0;rwp_actor*a=&s->actors[i];if(!a->active)return 1;
 rwp_event e;event_base(&e,a,&a->threads[0].now,0);e.kind=RWP_FAMILIAR_REMOVE;e.reason=why;if(!send(s,&e))return 0;
 detach(s,a,why);if(a->linked&&s->actors[a->parent].generation==a->parent_generation&&s->actors[a->parent].linked_child_count)--s->actors[a->parent].linked_child_count;a->active=0;++s->removed;return 1;
}
static int tick_actor(rwp_state*,rwp_actor*,int);
static int enter(rwp_state*,rwp_actor*,int);
static int spawn_familiar(rwp_state*s,rwp_actor*parent,rwp_context*c,const rwp_fact*f){
 if(parent->hp<=0||parent->suppress_death_effects)return 1;
 unsigned i;for(i=0;i<RWP_ACTORS&&s->actors[i].active;i++);if(i==RWP_ACTORS)return fail(s,RWP_CAPACITY);
 rwp_actor*a=&s->actors[i];memset(a,0,sizeof*a);defaults(a);a->id=i;a->generation=++s->generation;a->active=1;a->sub=(unsigned)V(f,0);
 rm_vec p={read_arg(s,parent,c,f,1),read_arg(s,parent,c,f,2)};if(f->op==91||f->op==94){p.x+=parent->motion.world.x;p.y+=parent->motion.world.y;}
 unsigned base=f->op>=93?4:3;int supplied_hp=read_integer(s,parent,c,f,base),supplied_item=read_integer(s,parent,c,f,base+1),supplied_score=read_integer(s,parent,c,f,base+2);if(supplied_hp>=0)a->hp=supplied_hp;a->phase_starting_life=a->hp;
 if(!rm_init(&a->motion,p,(rm_vec){0,0},0))return fail(s,RWP_MOTION_FAILED);
 a->threads[0].active=1;a->threads[0].now=*c;a->threads[0].now.repeating_ex=-1;memset(a->threads[0].now.interpolation,0,sizeof a->threads[0].now.interpolation);if(!set_sub(s,&a->threads[0].now,a->sub))return 0;
 /* Allocate host identity before synchronous ECL: the source already owns an
    enemy slot when those initial presentation/shot operations execute. */
 rwp_event e;event_base(&e,a,c,f);e.kind=RWP_FAMILIAR_SPAWN;e.sub=a->sub;e.age=0;e.hp=a->hp;e.item_drop=a->item_drop;e.score=a->score;e.args[0]=(float)a->hp;e.args[1]=(float)a->item_drop;e.args[2]=(float)a->score;e.args[3]=(float)a->sub;e.args[4]=a->hitbox.x;e.args[5]=a->hitbox.y;e.argc=6;
 if(!send(s,&e))return 0;if(!a->active)return 1;++s->spawned;
 /* SpawnEnemy2 copies variables 0x78 bytes, not interpolation or time. */
 {int result=tick_actor(s,a,0);if(!result)return 0;if(result==2){a->active=1;return rwp_remove(s,a->id,RWP_REMOVE_SCRIPT);}}
 /* SpawnEnemy2 restores nonnegative supplied life after synchronous RunEcl. */
 if(supplied_hp>=0)a->hp=supplied_hp;a->item_drop=(int8_t)supplied_item;if(supplied_score>=0)a->score=supplied_score;a->phase_starting_life=a->hp;
 if(f->op>=93)return 1; a->collision=0;a->linked=1;a->parent=parent->id;a->parent_generation=parent->generation;a->youkai_aligned=s->player_youkaimode;
 if(f->op==92){a->inherited_offset=1;a->motion.offset=parent->motion.position;a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};}
 ++parent->linked_child_count;event_base(&e,a,&a->threads[0].now,f);e.kind=RWP_FAMILIAR_READY;e.sub=a->sub;return send(s,&e);
}
static int shoot(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f){
 if(a->hp<=0)return 1;float dx=a->motion.world.x-s->player.x,dy=a->motion.world.y-s->player.y;if(a->minimum_player_distance_squared>0&&dx*dx+dy*dy<a->minimum_player_distance_squared)return 1;
 rwp_event e;event_base(&e,a,c,f);e.kind=RWP_SHOT;
 rb_descriptor*d=&e.shot;d->mode=(rb_mode)(f->op-96);d->type=read_integer(s,a,c,f,0);d->count1=read_integer(s,a,c,f,2);d->count2=read_integer(s,a,c,f,3);d->angle=read_arg(s,a,c,f,6);d->speed1=read_arg(s,a,c,f,4);d->angle_step=read_arg(s,a,c,f,7);d->speed2=read_arg(s,a,c,f,5);d->flags=(unsigned)V(f,8);d->color=read_integer(s,a,c,f,1);d->spawn_sound=a->spawn_sound;
 e.transforms=a->transforms;e.origin.x+=a->shoot_offset.x;e.origin.y+=a->shoot_offset.y;
 if(s->error)return 0;if(rb_apply_rank(d,&a->rank_influence,s->rank,s->source_spell_id>=0)!=RB_OK)return fail(s,RWP_BAD_INPUT);
 if(!send(s,&e))return 0;++s->shots;return 1;
}
static int random_move(rwp_state*s,rwp_actor*a,int duration,unsigned easing,float speed){
 float angle;if(s->player.x<a->motion.position.x)angle=wrap(unit(s)*(PI/2.f)+2.356194496154785f);else angle=unit(s)*(PI/2.f)-.7853981852531433f;
 if(a->motion.position.x<a->bounds[0]+96.f){if(angle>PI/2.f)angle=PI-angle;else if(angle< -PI/2.f)angle=-PI-angle;}
 if(a->motion.position.x>a->bounds[2]-96.f){if(angle<PI/2.f&&angle>=0)angle=PI-a->motion.angle;else if(angle> -PI/2.f&&angle<=0)angle=-PI-angle;}
 if(a->motion.position.y<a->bounds[1]+48.f&&angle<0)angle=-angle;
 if(a->motion.position.y>a->bounds[3]-48.f&&angle>0)angle=-angle;
 return !s->error&&(rm_move_direction(&a->motion,duration,easing,angle,speed)||fail(s,RWP_MOTION_FAILED));
}
static int ex_dispatch(rwp_state*s,rwp_actor*a,rwp_context*c,const rwp_fact*f,int n){
 int value=f->argc>1?read_integer(s,a,c,f,1):0;
 switch(n){
 case 0:s->night_blindness_alpha=c->iv[0];s->night_blindness_radius=c->fv[0];break;
 case 19:c->iv[0]=s->current_spell;break;
 case 18:if(value!=1&&value!=2&&value!=3&&value!=4)return fail(s,RWP_UNSUPPORTED);s->frame_scale=1.f/value;break;
 case 24:if(s->captured_spellcards<0)return fail(s,RWP_BAD_INPUT);c->iv[0]=s->captured_spellcards;break;
 case 26:s->scripted_freeze=value&255;break;
 case 30:s->screen_effect_counter=value;break;
 case 14:
  if(!s->bullets)return fail(s,RWP_BAD_INPUT);
  for(unsigned i=0;i<RB_CAPACITY;i++){rb_bullet*b=&s->bullets->base.bullets[i];rwbt_extra*x=&s->bullets->extra[i];if(!b->state||!(b->flags&(uint32_t)c->iv[0]))continue;
   if(x->anm_type==1){x->anm_type=0;x->additive=1;x->sprite_offset+=16;x->alpha=0;x->collision_disabled=1;b->velocity=(rb_vec){cosf(b->angle)*s->frame_scale*c->fv[1],sinf(b->angle)*s->frame_scale*c->fv[1]};}
   else if(x->anm_type==0){x->anm_type=2;x->alpha=0;x->alpha_timer=0;x->alpha_fraction=0;}
   else{x->anm_type=1;x->additive=0;x->sprite_offset-=16;x->collision_disabled=0;x->alpha=255;b->velocity=(rb_vec){cosf(b->angle)*s->frame_scale*b->speed,sinf(b->angle)*s->frame_scale*b->speed};}
  }break;
 case 25:{if(!s->special_laser_probe)return fail(s,RWP_BAD_INPUT);rl_vec origin={a->motion.world.x-c->fv[0],a->motion.world.y-c->fv[1]};rl_rect r={{origin.x+295.f,origin.y},{590.f,224.f},origin,a->main_anm_rotation,1};if(a->control.boss_timer%12==0)s->special_laser_probe(s->special_laser_context,&r);r.size.y=288.f;r.graze=0;s->special_laser_probe(s->special_laser_context,&r);break;}
 case 27:
  if(!s->bullets)return fail(s,RWP_BAD_INPUT);
  for(unsigned i=0;i<RB_CAPACITY;i++){rb_bullet*b=&s->bullets->base.bullets[i];if(!b->state||!(b->flags&0x100000u))continue;c->fv[0]=b->angle;
   unsigned slot;for(slot=0;slot<RWP_ACTORS&&s->actors[slot].active;slot++);if(slot==RWP_ACTORS)s->spawn_from_bullet_dropped++;else{
    rwp_fact spawn={.op=93,.argc=7,.types="NfffSSS"};spawn.raw[0]=(uint32_t)c->extra_i[2];memcpy(&spawn.raw[1],&b->position.x,4);memcpy(&spawn.raw[2],&b->position.y,4);spawn.raw[4]=800;spawn.raw[5]=(uint32_t)-2;spawn.raw[6]=10;if(!spawn_familiar(s,a,c,&spawn))return 0;
   }b->flags&=~0x100000u;
  }break;
 case 28:case 29:{
  if(!s->bullets||value<1||value>4)return fail(s,RWP_BAD_INPUT);float scale=n==28?1.f/value:1.f/s->frame_scale;
  if(n==28)s->frame_scale=scale;
  for(unsigned i=0;i<RB_CAPACITY;i++){rb_bullet*b=&s->bullets->base.bullets[i];rwbt_extra*x=&s->bullets->extra[i];if(!b->state)continue;b->velocity.x*=scale;b->velocity.y*=scale;
   if(n==28){x->saved_type=b->type;x->saved_color=b->color;x->scaled_sprite=b->type==6;if(x->scaled_sprite)b->color=15;}
   else if(b->type==6&&x->scaled_sprite){b->type=x->saved_type;b->color=x->saved_color;x->scaled_sprite=0;}
  }
  if(n==29){if(1.f/value<1.f)s->time_scale_flags|=0x20;s->frame_scale=1.f;}break;
 }
 /* These attested EX callbacks are presentation-only or source item requests;
    the event is mandatory, so the host cannot silently discard gameplay items. */
 case 1:case 5:case 10:case 13:case 22:case 23:case 31:break;
 default:return fail(s,RWP_UNSUPPORTED);
 }
 rwp_event e;event_base(&e,a,c,f);e.kind=RWP_HOST_EFFECT;e.argc=2;e.integer_args[0]=n;e.integer_args[1]=value;e.args[0]=(float)n;e.args[1]=(float)value;return !s->error&&send(s,&e);
}
static int call_remote(rwp_state*s,int boss,unsigned sub){
 for(unsigned i=0;i<RWP_ACTORS;i++){rwp_actor*q=&s->actors[i];if(q->active&&q->boss_linked&&q->boss_slot==boss){rwp_thread*t=&q->threads[0];if(t->depth>=RWP_STACK)return fail(s,RWP_CAPACITY);t->now.pc++;t->stack[t->depth++]=t->now;if(!set_sub(s,&t->now,sub))return 0;memcpy(t->now.call_i,s->shared_i,sizeof s->shared_i);memcpy(t->now.call_f,s->shared_f,sizeof s->shared_f);return 1;}}
 return fail(s,RWP_BAD_INPUT);
}
static int interpolation_tail(rwp_state*s,rwp_actor*a,rwp_context*c){
 if(a->hp<=0)return 1;if(c->repeating_ex>=0&&!ex_dispatch(s,a,c,&s->facts[c->repeating_token],c->repeating_ex))return 0;rm_vec saved=a->motion.position;int restore=0;
 for(unsigned j=0;j<8;j++){rwp_interpolation*p=&c->interpolation[j];if(!p->active)continue;if(!rwc_tick_parts(&p->timer,&p->fraction,s->frame_scale))return fail(s,RWP_BAD_INPUT);if(p->timer>=p->duration){p->timer=p->duration;p->fraction=0;}float t=rwc_value(p->timer,p->fraction)/(float)p->duration;
 if((p->curve!=7&&p->curve!=0&&p->curve!=4)||(p->easing<0||p->easing>6))return fail(s,RWP_UNSUPPORTED);
 float q=1.f-t;switch(p->easing){case 1:t=t*t;break;case 2:t=t*t*t;break;case 3:t=t*t*t*t;break;case 4:t=1.f-q*q;break;case 5:t=1.f-q*q*q;break;case 6:t=1.f-q*q*q*q;break;}
 float w0=(t-1.f)*(t-1.f)*(2.f*t+1.f),w1=t*t*(3.f-2.f*t),w2=(1.f-t)*(1.f-t)*t,w3=(t-1.f)*t*t;
 float v=p->curve==7?w0*p->p[0]+w1*p->p[1]+w2*p->p[2]+w3*p->p[3]:(p->p[1]-p->p[0])*t+p->p[0];if(!put(s,a,c,p->variable,v))return 0;if(p->timer>=p->duration)p->active=0;if(p->variable==10042||p->variable==10043)restore=1;
 }
 if(restore){a->motion.velocity=(rm_vec){a->motion.position.x-saved.x,a->motion.position.y-saved.y};a->motion.angle=atan2f(a->motion.velocity.y,a->motion.velocity.x);a->motion.position=saved;}
 return 1;
}
static int run_thread(rwp_state*s,rwp_actor*a,unsigned slot){
 a->active_context=slot;rwp_thread*t=&a->threads[slot];unsigned budget=10000;
 while(t->active){
  rwp_context*c=&t->now;
  if(!slot&&a->pending_slot>=0){int pending=a->pending_slot;a->pending_slot=-1;if(t->depth>=RWP_STACK)return fail(s,RWP_CAPACITY);c->pc++;t->stack[t->depth++]=*c;if(!set_sub(s,c,(unsigned)a->subroutine[pending]))return 0;continue;}
  a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
  if(c->secondary>0){if(!rwc_dec_parts(&c->secondary,&c->secondary_fraction,1,s->frame_scale))return fail(s,RWP_BAD_INPUT);goto held;}
  if(c->pc>=s->sub_ranges[c->sub].end)break; /* source sentinel never matches */
  const rwp_fact*f=&s->facts[c->pc];if(c->time!=f->time)break;
  if(a->linked&&!(f->form&(a->youkai_aligned?64u:32u))){++c->pc;continue;}
  if(!budget--)return fail(s,RWP_UNSUPPORTED);
  s->error_offset=f->offset;s->error_opcode=f->op;
  a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
  unsigned next=c->pc+1;float x,y,z;int n;
#define A(k) read_arg(s,a,c,f,(k))
#define I(k) read_integer(s,a,c,f,(k))
#define W(v) put(s,a,c,(int)V(f,0),(v))
#define WI(v) put_integer(s,a,c,(int)V(f,0),(v))
  switch(f->op){
  case 0:case 3:break; /* attested default-dispatch no-op */
  case 1:
   a->active=0;return 2; /* TERMINATE skips all RunEcl tails */
  case 2:c->secondary=I(0);c->secondary_fraction=0;break;
  case 4:c->time=(int)V(f,0);c->time_fraction=0;next=f->target;break;
  case 5:n=(int32_t)((uint32_t)I(2)-1u);if(!put_integer(s,a,c,(int)V(f,2),n))return 0;if(n>0){c->time=(int)V(f,0);c->time_fraction=0;next=f->target;}break;
  case 6:if(!WI(I(1)))return 0;break;
  case 7:x=A(1);if(!W(x))return 0;break;
  case 9:{unsigned u;if(!s->random_u16(s->context,&u)||u>65535)return fail(s,RWP_RNG_MISSING);x=A(1)*(u&1?1.f:-1.f);if(!W(x))return 0;break;}
  case 10:if(!WI((int32_t)((uint32_t)I(0)+(uint32_t)I(1))))return 0;break;
  case 11:if(!WI((int32_t)((uint32_t)I(0)-(uint32_t)I(1))))return 0;break;
  case 12:if(!WI((int32_t)((uint32_t)I(0)*(uint32_t)I(1))))return 0;break;
  case 13:{int32_t lhs=I(0),rhs=I(1);if(!rhs||(lhs==INT_MIN&&rhs==-1))return fail(s,RWP_BAD_INPUT);if(!WI(lhs/rhs))return 0;break;}
  case 20:if(!WI((int32_t)((uint32_t)I(1)+(uint32_t)I(2))))return 0;break;
  case 22:if(!WI((int32_t)((uint32_t)I(1)*(uint32_t)I(2))))return 0;break;
  case 32:x=A(1);if(!W(sinf(x)))return 0;break;
  case 33:x=A(1);if(!W(cosf(x)))return 0;break;
  case 82:x=A(0);a->minimum_player_distance_squared=x*x;break;
  case 147:case 159:if(!presentation(s,a,c,f))return 0;break;
  case 21:if(!WI((int32_t)((uint32_t)I(1)-(uint32_t)I(2))))return 0;break;
  case 31:if(!WI((int32_t)((uint32_t)I(0)-1u)))return 0;break;
  case 15:x=A(1);y=A(0);if(!W(y+x))return 0;break;
  case 16:x=A(1);y=A(0);if(!W(y-x))return 0;break;
  case 17:x=A(1);y=A(0);if(!W(y*x))return 0;break;
  case 18:x=A(1);y=A(0);if(x==0||!W(y/x))return fail(s,RWP_BAD_INPUT);break;
  case 23:{int32_t lhs=I(1),rhs=I(2);if(!rhs||(lhs==INT_MIN&&rhs==-1))return fail(s,RWP_BAD_INPUT);if(!WI(lhs/rhs))return 0;break;}
  case 24:{int32_t lhs=I(1),rhs=I(2);if(!rhs||(lhs==INT_MIN&&rhs==-1))return fail(s,RWP_BAD_INPUT);if(!WI(lhs%rhs))return 0;break;}
  case 25:x=A(1);y=A(2);if(!W(x+y))return 0;break;
  case 26:x=A(1);y=A(2);if(!W(x-y))return 0;break;
  case 27:x=A(1);y=A(2);if(!W(x*y))return 0;break;
  case 28:x=A(1);y=A(2);if(y==0||!W(x/y))return fail(s,RWP_BAD_INPUT);break;
  case 30:if(!WI((int32_t)((uint32_t)I(0)+1u)))return 0;break;
  case 34:{float x1=A(1),y1=A(2),x2=A(3),y2=A(4);if(!W(atan2f(y2-y1,x2-x1)))return 0;break;}
  case 36:{unsigned j;for(j=0;j<8;j++)if(!c->interpolation[j].active||c->interpolation[j].variable==(int)V(f,0))break;if(j==8)return fail(s,RWP_CAPACITY);rwp_interpolation*p=&c->interpolation[j];p->active=1;p->variable=(int)V(f,0);p->timer=0;p->fraction=0;p->duration=I(1);p->curve=I(2);p->easing=I(3);for(unsigned k=0;k<4;k++)p->p[k]=A(k+4);if(p->duration<=0||(p->curve!=7&&p->curve!=0&&p->curve!=4)||(p->easing<0||p->easing>6))return fail(s,RWP_UNSUPPORTED);break;}
  case 37:x=A(0);if(!W(wrap(x)))return 0;break;
  case 38:x=A(2);y=A(3);if(!put(s,a,c,(int)V(f,0),cosf(x)*y)||!put(s,a,c,(int)V(f,1),sinf(x)*y))return 0;break;
  case 40:case 41:case 42:case 43:case 44:case 45:case 46:case 47:case 48:case 49:case 50:case 51:
   x=f->op&1?A(0):0;y=f->op&1?A(1):0;switch(f->op){case 40:n=I(0)==I(1);break;case 41:n=x==y;break;case 42:n=I(0)!=I(1);break;case 43:n=x!=y;break;case 44:n=I(0)<I(1);break;case 45:n=x<y;break;case 46:n=I(0)<=I(1);break;case 47:n=x<=y;break;case 48:n=I(0)>I(1);break;case 49:n=x>y;break;case 50:n=I(0)>=I(1);break;default:n=x>=y;}
   if(n){c->time=(int)V(f,2);c->time_fraction=0;next=f->target;}break;
  case 52:
   if(t->depth>=RWP_STACK)return fail(s,RWP_CAPACITY);c->pc=next;t->stack[t->depth++]=*c;
   if(!set_sub(s,c,(unsigned)V(f,0)))return 0;memcpy(c->call_i,s->shared_i,sizeof c->call_i);memcpy(c->call_f,s->shared_f,sizeof c->call_f);continue;
  case 53:
   if(!t->depth){if(!slot)return fail(s,RWP_UNSUPPORTED);t->active=0;return 1;}
   *c=t->stack[--t->depth];continue;
  case 63:a->motion_fraction=0;x=A(0);y=A(1);a->motion.position=(rm_vec){x,y};break;
  case 65:a->motion_fraction=0;x=A(0);y=A(1);if(!rm_set_polar(&a->motion,wrap(x),y))return fail(s,RWP_MOTION_FAILED);break;
  case 70:a->motion.angular_velocity=A(0);a->motion.mode=RM_POLAR;break;
  case 71:a->motion.acceleration=A(0);a->motion.mode=RM_POLAR;break;
  case 64:a->motion_fraction=0;n=I(0);x=A(1);y=A(2);z=A(3);if(!rm_move_to(&a->motion,n,(unsigned)x,(rm_vec){y,z}))return fail(s,RWP_MOTION_FAILED);break;
  case 66:a->motion_fraction=0;n=I(0);x=A(1);y=A(2);z=A(3);if(!rm_move_direction(&a->motion,n,(unsigned)x,y,z))return fail(s,RWP_MOTION_FAILED);break;
  case 67:a->motion_fraction=0;n=I(0);x=A(1);y=A(2);if(!random_move(s,a,n,(unsigned)x,y))return 0;break;
  case 72:a->motion_fraction=0;{int duration=I(0);rm_vec center={A(1),A(2)};float angle=A(3),av=A(4),radius=A(5),rv=A(6);if(!rm_orbit(&a->motion,duration,center,angle,radius,av,rv))return fail(s,RWP_MOTION_FAILED);break;}
  case 76:a->clamp=0;break;
  case 73:a->motion_fraction=0;n=I(0);x=A(1);y=A(2);z=A(3);if(!rm_orbit(&a->motion,n,a->motion.position,x,0,y,z))return fail(s,RWP_MOTION_FAILED);break;
  case 74:a->motion_fraction=0;n=I(0);x=A(1);y=A(2);if(!rm_orbit(&a->motion,n,a->motion.origin,a->motion.orbit_angle,a->motion.orbit_radius,x,y))return fail(s,RWP_MOTION_FAILED);break;
  case 75:for(unsigned j=0;j<4;j++)a->bounds[j]=A(j);a->clamp=1;break;
  case 78:a->secondary_hitbox=(rb_vec){A(0),A(1)};if(!presentation(s,a,c,f))return 0;break;
  case 77:a->hitbox=(rb_vec){A(0),A(1)};if(!presentation(s,a,c,f))return 0;break;
  case 79:case 80:case 81:{n=I(0);if(f->op==79){a->accepts_damage=!(n&1);a->collision=!(n&2);a->damageable=!(n&4);a->no_sprite=!!(n&8);a->allow_offscreen=!!(n&16);a->no_death=!!(n&32);}else{int enable=f->op==81;if(n&1)a->accepts_damage=enable;if(n&2)a->collision=enable;if(n&4)a->damageable=enable;if(n&8)a->no_sprite=!enable;if(n&16)a->allow_offscreen=!enable;if(n&32)a->no_death=!enable;}a->control.damageable=a->damageable;if(!presentation(s,a,c,f))return 0;break;}
  case 83:a->form_effect=I(0);if(!presentation(s,a,c,f))return 0;break;
  case 90:case 91:case 92:case 93:case 94:if(!spawn_familiar(s,a,c,f))return 0;break;
  case 95:if(!rwp_kill_nonboss(s))return 0;if(!presentation(s,a,c,f))return 0;break;
  case 96:case 97:case 98:case 99:case 100:case 101:case 102:case 103:case 104:if(a->hp>0){if(a->shooter.deferred){a->shooter.pending_token=c->pc;a->shooter.has_pending=1;}else if(!shoot(s,a,c,f))return 0;}break;
  case 105:case 106:{int interval;unsigned initial=0;n=I(0);if(rb_interval(n,s->rank,&interval)!=RB_OK)return fail(s,RWP_BAD_INPUT);if(interval&&f->op==106&&(!s->random_bounded(s->context,(unsigned)interval,&initial)||initial>=(unsigned)interval))return fail(s,RWP_RNG_MISSING);if(rb_set_interval(&a->shooter,n,s->rank,(int)initial)!=RB_OK)return fail(s,RWP_BAD_INPUT);break;}
  case 107:a->shooter.deferred=1;break;
  case 108:a->shooter.deferred=0;break;
  case 152:a->rank_influence=(rb_rank_influence){I(2),I(3),I(4),I(5),A(0),A(1)};break;
  case 175:s->suppress_timeline_spawns=I(0);if(!presentation(s,a,c,f))return 0;break; /* reached instructions explicitly disable interval */
  case 110:a->shoot_offset=(rb_vec){A(0),A(1)};break;
  case 111:n=I(0);if(n<0||n>=18)return fail(s,RWP_BAD_INPUT);a->transforms.records[n]=(rbt_record){.kind=(uint32_t)I(1),.allow_while_active=I(2),.duration=I(3),.repeat=I(4),.a=A(5),.b=A(6)};break;
  case 113:n=I(0);if(n>=0)a->spawn_sound=n;a->transforms.transform_sound=I(1);break;
  case 114:case 115:{
   rwp_event e;event_base(&e,a,c,f);e.kind=RWP_LASER;
   rl_desc*d=&e.laser;d->aimed=f->op==115;d->origin=(rl_vec){a->motion.world.x+a->shoot_offset.x,a->motion.world.y+a->shoot_offset.y};
   d->type=(uint16_t)V(f,0);d->color=(uint16_t)I(1);d->angle=A(2);d->speed=A(3);d->start=A(4);d->end=A(5);d->length=A(6);d->width=A(7);d->startup=I(8);d->duration=I(9);d->shrink=I(10);d->hit_start=(int)V(f,11);d->hit_end=(int)V(f,12);d->flags=(uint16_t)V(f,13);
   if(s->error)return 0;rl_result result=rwl_create(&s->lasers,&a->laser_slots,d,(rl_vec){s->player.x,s->player.y});if(result==RL_INVALID)return fail(s,RWP_BAD_INPUT);if(result==RL_FULL)s->laser_full_returns++;if(!send(s,&e))return 0;if(result==RL_OK){s->lasers_created++;int li=a->laser_slots.slot[a->laser_slots.selected];s->laser_clock.active[li]=0;s->laser_clock.fraction[li]=0;}break;}
  case 162:if(!presentation(s,a,c,f))return 0;break;
  case 122:if(!source_control(s,a,c,f,RBC_START_SPELL))return 0;break;
  case 123:if(!source_control(s,a,c,f,RBC_END_SPELL))return 0;break;
  /* Boss control is owned by RBC. These source executions also refresh fields
     when reached on a local-clock back edge, never fabricate a transition. */
  case 126:n=I(1);if(n<0||n>=8)return fail(s,RWP_BAD_INPUT);a->subroutine[n]=I(0);break;
  case 127:n=I(0);if(n>=8)return fail(s,RWP_BAD_INPUT);if(n==0)s->boss_present=1;else if(n<0&&a->boss_slot>=0&&a->boss_slot<4)s->boss_present=0;a->boss_slot=n;a->boss_linked=n>=0;if(n>=0)a->minimum_player_distance_squared=0;if(!presentation(s,a,c,f))return 0;break;
  case 129:if(!s->spell_practice||!s->death_dissolve_mode)a->control.death_mode=I(0)&3;break;
  case 130:if(!s->spell_practice||!s->death_dissolve_mode)a->control.death_target=I(0);break;
  case 131:a->phase_starting_life=a->hp=a->control.hp=I(0);break;
  case 132:a->control.boss_timer=(unsigned)I(0);a->boss_fraction=0;break;
  case 133:n=I(0);if(n<0||n>=4)return fail(s,RWP_BAD_INPUT);a->life_threshold[n]=I(1);if(!s->spell_practice||!s->death_dissolve_mode)a->life_target[n]=I(2);break;
  case 134:a->control.timer_limit=I(0);if(!s->spell_practice||!s->death_dissolve_mode)a->control.timer_target=I(1);a->control.boss_timer=0;a->boss_fraction=0;break;
  case 135:{n=I(0);int sub=I(1);if(n<0||n>=4)return fail(s,RWP_BAD_INPUT);rwp_thread*q=&a->threads[n+1];memset(q,0,sizeof*q);if(sub>=0){q->active=1;q->now=*c;q->now.repeating_ex=-1;memset(q->now.interpolation,0,sizeof q->now.interpolation);if(!set_sub(s,&q->now,(unsigned)sub))return 0;}break;}
  case 136:if(!ex_dispatch(s,a,c,f,I(0)))return 0;break;
  case 137:c->repeating_ex=I(0);c->repeating_token=c->pc;break;
  case 138:if(!rwc_inc_parts(&c->time,&c->time_fraction,I(0),s->frame_scale))return fail(s,RWP_BAD_INPUT);break;
  case 87:{int boss=I(2);for(unsigned j=0;j<RWP_ACTORS;j++){rwp_actor*q=&s->actors[j];if(q->active&&q->boss_linked&&q->boss_slot==boss){x=(f->mask&2)?resolve(s,q,&q->threads[q->active_context].now,(int)V(f,1)):(float)V(f,1);if(!W(x))return 0;break;}}break;}
  case 157:a->trail_flags=I(0);a->trail_history=I(1);a->trail_collision=I(2);a->trail_stride=I(3);if(a->trail_collision!=0)return fail(s,RWP_UNSUPPORTED);if(!presentation(s,a,c,f))return 0;break; /* Selected trails have zero collision length: rendering only. */
  case 165:a->main_anm_rotation=A(0);if(!presentation(s,a,c,f))return 0;break;
  case 88:if(!call_remote(s,I(0),(unsigned)V(f,1)))return 0;break;
  case 125:if(!rwp_pending_slot(s,a->id,(unsigned)I(0)))return 0;continue;
  case 116:case 117:case 118:case 119:case 120:case 121:case 154:case 167:case 170:case 171:case 172:{
   n=f->op==154?0:I(0);x=f->argc>1?A(1):0;y=f->argc>2?A(2):0;
   int value=rwl_command(&s->lasers,&a->laser_slots,(int)f->op,n,x,y,(rl_vec){a->motion.world.x,a->motion.world.y},(rl_vec){s->player.x,s->player.y});
   if(value<0)return fail(s,RWP_BAD_INPUT);if(f->op==120)c->extra_i[2]=value;break;}

  case 184:s->bonus_updates_disabled=I(0)&1;if(!presentation(s,a,c,f))return 0;break;
  case 173:a->pause_timer=I(0)&1;if(!presentation(s,a,c,f))return 0;break;
  case 176:a->pause_timer=1;s->death_dissolve_mode=1;s->player_shots_suppressed=0;if(!presentation(s,a,c,f))return 0;break;
  case 155:a->timeout_spell=I(0)&1;s->spell_score_limit=99999990;if(!presentation(s,a,c,f))return 0;break;
  case 183:a->no_damage_during_stop=I(0)&1;if(!presentation(s,a,c,f))return 0;break;
  case 177:a->phase_starting_life=I(0);break;
  case 179:case 180:case 181:case 182:case 112:case 141:case 142:case 168:if(!presentation(s,a,c,f))return 0;break;
  case 153:a->control.timer_target=a->control.death_target;a->control.boss_timer=0;a->boss_fraction=0;break;
  case 160:a->damage_reduction=I(0);a->damage_fraction=0;a->control.damage_reduction=a->damage_reduction;break;
  case 144:a->point_drop_count=I(0);a->power_drop_count=I(1);if(!presentation(s,a,c,f))return 0;break;
  case 61:case 54:case 55:case 57:case 58:case 59:case 145:case 62:case 124:case 128:case 139:case 140:case 148:case 158:case 174:
   if(!presentation(s,a,c,f))return 0;break;
  default:return fail(s,RWP_UNSUPPORTED);
  }
#undef WI
#undef I
#undef W
#undef A
  if(s->error)return 0;c->pc=next;
  /* SET_SECONDARY_TIME is consumed at the next redispatch in this SAME run.
     It holds the ECL clock, yet interpolation and movement still tick. */
  if(c->secondary>0){if(!rwc_dec_parts(&c->secondary,&c->secondary_fraction,1,s->frame_scale))return fail(s,RWP_BAD_INPUT);goto held;}
 }
 if(t->active){if(!interpolation_tail(s,a,&t->now))return 0;if(t->now.time==INT_MAX)return fail(s,RWP_BAD_INPUT);if(!rwc_tick_parts(&t->now.time,&t->now.time_fraction,s->frame_scale))return fail(s,RWP_BAD_INPUT);}
 return 1;
held:
 return interpolation_tail(s,a,&t->now);
}
static int tick_actor(rwp_state*s,rwp_actor*a,int integrate){
 if(!a->active)return 1;
 for(unsigned slot=0;slot<RWP_CONTEXTS;slot++)if(a->threads[slot].active){int r=run_thread(s,a,slot);if(!r)return 0;if(r==2)return 2;}
 a->active_context=0;if(!rwc_motion_tick(&a->motion,&a->motion_fraction,s->frame_scale,1))return fail(s,RWP_MOTION_FAILED);
 if(a->hp>0&&a->shooter.interval>0){if(!rwc_tick_parts(&a->shooter.timer,&a->shoot_fraction,s->frame_scale))return fail(s,RWP_BAD_INPUT);if(a->shooter.timer>=a->shooter.interval){if(!a->shooter.has_pending)return fail(s,RWP_UNSUPPORTED);if(!shoot(s,a,&a->threads[0].now,&s->facts[a->shooter.pending_token]))return 0;a->shooter.timer=0;a->shoot_fraction=0;}}
 if(integrate){
  if(a->clamp){if(a->motion.position.x<a->bounds[0])a->motion.position.x=a->bounds[0];if(a->motion.position.x>a->bounds[2])a->motion.position.x=a->bounds[2];if(a->motion.position.y<a->bounds[1])a->motion.position.y=a->bounds[1];if(a->motion.position.y>a->bounds[3])a->motion.position.y=a->bounds[3];}
  a->motion.last_displacement=(rm_vec){a->motion.position.x-a->motion.previous.x,a->motion.position.y-a->motion.previous.y};a->motion.previous=a->motion.position;
  a->motion.position.x+=(a->motion.mirrored?-a->motion.velocity.x:a->motion.velocity.x)*s->frame_scale;a->motion.position.y+=a->motion.velocity.y*s->frame_scale;
  if(a->clamp){if(a->motion.position.x<a->bounds[0])a->motion.position.x=a->bounds[0];if(a->motion.position.x>a->bounds[2])a->motion.position.x=a->bounds[2];if(a->motion.position.y<a->bounds[1])a->motion.position.y=a->bounds[1];if(a->motion.position.y>a->bounds[3])a->motion.position.y=a->bounds[3];}
  if(a->inherited_offset&&a->linked)a->motion.offset=s->actors[a->parent].motion.position;
  a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
 }
 ++a->age;return 1;
}

static int control_event(rwp_state*s,rwp_actor*a,rbc_event_kind kind,int from){rwp_event e;event_base(&e,a,&a->threads[0].now,0);e.kind=RWP_CONTROL;e.control=(rbc_event){.kind=kind,.entity=a->id,.age=a->age,.sub=(int)a->sub,.from_sub=from,.hp=a->hp,.death_target=a->control.death_target,.timer_target=a->control.timer_target,.timer_limit=a->control.timer_limit,.spell_id=s->source_spell_id};return send(s,&e);}
static int enter(rwp_state*s,rwp_actor*a,int sub){if(sub<0)return fail(s,RWP_UNSUPPORTED);a->sub=(unsigned)sub;a->threads[0].active=1;return set_sub(s,&a->threads[0].now,(unsigned)sub);}
static void reset_contexts(rwp_actor*a){for(unsigned j=1;j<RWP_CONTEXTS;j++)memset(&a->threads[j],0,sizeof a->threads[j]);a->threads[0].depth=0;reset_shots(a);}
static int transition(rwp_state*s,rwp_actor*a,int sub,rbc_event_kind why){int from=(int)a->sub;reset_contexts(a);detach(s,a,why==RBC_TIMEOUT?RWP_REMOVE_TIMEOUT:RWP_REMOVE_LIFE);
 /* Both life and timer callbacks kill all non-boss enemies and schedule their
    death callback in-place. Their own later slot scan owns death processing. */
 for(unsigned j=0;j<RWP_ACTORS;j++){rwp_actor*q=&s->actors[j];if(!q->active||q->boss_slot>=0)continue;q->hp=0;if(q->control.death_target>=0){int target=q->control.death_target;q->control.death_target=-1;if(!enter(s,q,target))return 0;}}
 return control_event(s,a,why,from)&&enter(s,a,sub);
}
static int init_view(rwp_state*s,const rwp_challenge_info*ch,int current_spell,int rank,rwp_event_fn event,rwp_random_angle_fn angle,rwp_random_bounded_fn bounded,rwp_random_unit_fn random_unit,rwp_random_u16_fn random_u16,void*ctx){
 if(!s||!ch||!ch->data||!ch->data->facts||!ch->data->ranges||!ch->data->sub_count||rank<0||rank>32||!event||!angle||!bounded||!random_unit||!random_u16)return 0;
 memset(s,0,sizeof*s);s->challenge=ch;s->current_spell=current_spell;s->current_stage=ch->current_stage;s->difficulty=1;s->practice_mode=s->spell_practice=1;s->facts=ch->data->facts;s->sub_ranges=ch->data->ranges;s->sub_count=ch->data->sub_count;s->frame_scale=1;s->spell_timer_frames=-1;rl_init(&s->lasers);s->rank=rank;s->source_spell_id=-1;s->lastspell_gate=0;s->capture_state=1;s->event=event;s->random_angle=angle;s->random_bounded=bounded;s->random_unit=random_unit;s->random_u16=random_u16;s->context=ctx;s->player=(rb_vec){NAN,NAN};return 1;
}
int rwp_init(rwp_state*s,int current_spell,int rank,rwp_event_fn event,rwp_random_angle_fn angle,rwp_random_bounded_fn bounded,rwp_random_unit_fn random_unit,rwp_random_u16_fn random_u16,void*ctx){return init_view(s,rwp_challenge(current_spell),current_spell,rank,event,angle,bounded,random_unit,random_u16,ctx);}
#ifdef LWPACK_OWNED_BOARD3
int rwp_init_prepared(rwp_state*s,const rwp_challenge_info*ch,int rank,rwp_event_fn event,rwp_random_angle_fn angle,rwp_random_bounded_fn bounded,rwp_random_unit_fn random_unit,rwp_random_u16_fn random_u16,void*ctx){
 if(!ch||(ch->current_spell!=205&&ch->current_spell!=207&&ch->current_spell!=217))return 0;
 const rwp_challenge_info*allowed=rwp_challenge(ch->current_spell);
 if(!allowed||ch->display_number!=allowed->display_number||ch->current_stage!=allowed->current_stage||ch->difficulty!=allowed->difficulty||ch->practice_mode!=allowed->practice_mode||ch->spell_practice!=allowed->spell_practice||ch->initial_power!=allowed->initial_power||ch->pattern_sub!=allowed->pattern_sub||ch->initial_hp!=allowed->initial_hp||ch->name!=allowed->name||ch->ecl!=allowed->ecl||ch->enemy_anm!=allowed->enemy_anm)return 0;
 return init_view(s,ch,ch->current_spell,rank,event,angle,bounded,random_unit,random_u16,ctx);
}
#endif

int rwp_bind_bullets(rwp_state*s,rwbt_pool*b){if(!s||!b||s->error)return 0;s->bullets=b;return 1;}
int rwp_manual_bomb_allowed(const rwp_state*s){(void)s;return 0;}
int rwp_begin_failure(rwp_state*s){if(!s||s->error||!s->death_dissolve_mode||s->failure_pending)return 0;s->failure_pending=1;s->capture_state=0;s->scripted_freeze=0;return 1;}
int rwp_finish_failure(rwp_state*s){if(!s||s->error||!s->failure_pending)return 0;s->death_dissolve_mode=0;s->scripted_freeze=0;for(unsigned i=0;i<RWP_ACTORS;i++){rwp_actor*a=&s->actors[i];if(a->active&&a->boss_linked&&a->boss_slot>=0){detach(s,a,RWP_REMOVE_DEATH);a->hp=0;a->pause_timer=0;}}return 1;}
int rwp_bullet_collision_allowed(const rwp_state*s,unsigned i){return s&&s->bullets&&i<RB_CAPACITY&&!s->bullets->extra[i].collision_disabled;}
int rwp_spawn_mirrored(rwp_state*s,unsigned sub,rb_vec position,int hp,int item,int score,int mirror,unsigned*out){
 if(!s||s->error||!out||!isfinite(s->player.x)||!isfinite(s->player.y)||!isfinite(position.x)||!isfinite(position.y)||sub>=s->sub_count||(mirror!=0&&mirror!=1))return 0;
 unsigned i;for(i=0;i<RWP_ACTORS&&s->actors[i].active;i++);if(i==RWP_ACTORS)return fail(s,RWP_CAPACITY);
 rwp_actor*a=&s->actors[i];memset(a,0,sizeof*a);defaults(a);a->id=i;a->generation=++s->generation;a->active=1;a->sub=sub;if(hp>=0)a->hp=hp;a->phase_starting_life=a->hp;
 if(!rm_init(&a->motion,(rm_vec){position.x,position.y},(rm_vec){0,0},(unsigned)mirror)||!enter(s,a,(int)sub))return 0;
 *out=i;rwp_event e;event_base(&e,a,&a->threads[0].now,0);e.kind=RWP_FAMILIAR_SPAWN;if(!send(s,&e))return 0;++s->spawned;
 int r=tick_actor(s,a,0);if(r==2){a->active=1;return rwp_remove(s,i,RWP_REMOVE_SCRIPT);}if(r){a->item_drop=(int8_t)item;if(score>=0)a->score=score;a->phase_starting_life=a->hp;}return r;
}
int rwp_spawn(rwp_state*s,unsigned sub,rb_vec p,int hp,int item,int score,unsigned*out){return rwp_spawn_mirrored(s,sub,p,hp,item,score,0,out);}
int rwp_pending_slot(rwp_state*s,unsigned actor,unsigned slot){if(!s||s->error||actor>=RWP_ACTORS||slot>=8)return 0;rwp_actor*a=&s->actors[actor];if(!a->active)return 0;a->pending_slot=(int)slot;return 1;}
int rwp_tick_slot(rwp_state*s,unsigned index,rwp_damage_fn damage,void*ctx){
 if(!s||s->error||index>=RWP_ACTORS||!damage)return 0;rwp_actor*a=&s->actors[index];if(!a->active)return 1;
 if(a->suppress_death_effects)return rwp_remove(s,index,a->pending_reason);
 if((a->pause_timer&&(s->bomb_active||s->player_state))||a->force_pause){if(a->damage_reduction>0&&!rwc_dec_parts(&a->damage_reduction,&a->damage_fraction,1,s->frame_scale))return fail(s,RWP_BAD_INPUT);return 1;}
 if(a->linked)a->youkai_aligned=s->player_youkaimode;
 for(unsigned guard=0;;guard++){
  if(guard>=16)return fail(s,RWP_UNSUPPORTED);int r=tick_actor(s,a,1);if(!r)return 0;if(r==2){a->active=1;return rwp_remove(s,index,RWP_REMOVE_SCRIPT);}
  if(s->pre_callbacks){int keep=s->pre_callbacks(s->pre_callbacks_context,a);if(keep<0)return fail(s,RWP_HOST_FAILED);if(!keep)return rwp_remove(s,index,RWP_REMOVE_HOST);}
  int target=-1;for(unsigned j=0;j<4;j++)if(a->life_threshold[j]>=0&&a->hp<a->life_threshold[j]){a->phase_starting_life=a->hp=a->life_threshold[j];a->life_threshold[j]=-1;a->control.timer_limit=-1;target=a->life_target[j];break;}
  if(target>=0){if(!transition(s,a,target,RBC_LIFE_TRANSITION))return 0;continue;}
  if(a->control.timer_limit>=0&&a->control.boss_timer>=(unsigned)a->control.timer_limit){target=a->control.timer_target;int largest=0,k=-1;for(unsigned j=0;j<4;j++)if(a->life_threshold[j]>largest){largest=a->life_threshold[j];k=(int)j;}if(k>=0){a->phase_starting_life=a->hp=largest;a->life_threshold[k]=-1;}a->control.timer_limit=-1;a->control.timer_target=a->control.death_target;a->control.boss_timer=0;a->boss_fraction=0;if(!a->timeout_spell)s->capture_state=0;if(!transition(s,a,target,RBC_TIMEOUT))return 0;continue;}
  break;
 }
 int hit=damage(ctx,a);if(hit<0)return fail(s,RWP_HOST_FAILED);if(a->damageable)a->hp=hit>=a->hp?0:a->hp-hit;
 if(a->hp>0)a->death_latch=0;
 if(a->hp<=0&&!a->no_death&&!a->death_latch){a->death_latch=1;reset_contexts(a);a->control.timer_limit=-1;for(unsigned j=0;j<4;j++)a->life_threshold[j]=-1;detach(s,a,RWP_REMOVE_DEATH);
  if(!control_event(s,a,RBC_DEATH,(int)a->sub))return 0;
  if(a->boss_slot>=0&&a->control.death_mode!=2){if(a->boss_slot==0)s->boss_present=0;a->boss_linked=0;}
  if(a->control.death_mode==0)return rwp_remove(s,index,RWP_REMOVE_DEATH);
  if(a->control.death_mode==1)a->collision=a->damageable=a->accepts_damage=0;
  if(a->control.death_mode==3){a->hp=1;a->damageable=0;a->pause_timer=0;a->no_damage_during_stop=0;a->control.death_mode=0;}
  int target=a->control.death_target;a->control.death_target=-1;if(target>=0&&!enter(s,a,target))return 0;
 }
 if(a->control.boss_timer>=INT_MAX)return fail(s,RWP_BAD_INPUT);{int timer=(int)a->control.boss_timer;if(!rwc_tick_parts(&timer,&a->boss_fraction,s->frame_scale))return fail(s,RWP_BAD_INPUT);a->control.boss_timer=(unsigned)timer;}if(a->damage_reduction>0&&!rwc_dec_parts(&a->damage_reduction,&a->damage_fraction,1,s->frame_scale))return fail(s,RWP_BAD_INPUT);return 1;
}
int rwp_kill_nonboss(rwp_state*s){if(!s||s->error)return 0;for(unsigned j=0;j<RWP_ACTORS;j++){rwp_actor*q=&s->actors[j];if(q->active&&q->boss_slot<0&&!q->no_death){q->hp=0;q->pending_remove=1;q->pending_reason=RWP_REMOVE_KILL_ALL;if(q->linked&&s->actors[q->parent].linked_child_count)--s->actors[q->parent].linked_child_count;q->linked=0;if(q->control.death_target>=0){int target=q->control.death_target;q->control.death_target=-1;if(!enter(s,q,target))return 0;}}}return 1;}
int rwp_complete_stage_ready(void){return 0;} /* Production integration unverified. */

int rwp_marked_bullet(rwp_state*s,unsigned parent,rb_vec p){
 if(!s||s->error||parent>=RWP_ACTORS||!isfinite(p.x)||!isfinite(p.y))return 0;
 rwp_actor*a=&s->actors[parent];if(!a->active||a->active_context>=RWP_CONTEXTS)return 0;
 for(unsigned i=0;i<RWP_ACTORS;i++){rwp_actor*c=&s->actors[i];if(!c->active||!c->linked||c->parent!=parent||c->parent_generation!=a->generation)continue;rwp_context*cc=&c->threads[0].now;if(cc->extra_i[2])continue;float x=p.x-c->motion.world.x,y=p.y-c->motion.world.y;if(x*x+y*y<4096){cc->extra_i[2]=60;cc->iv[7]=a->threads[a->active_context].now.iv[7];}}
 return 1;
}

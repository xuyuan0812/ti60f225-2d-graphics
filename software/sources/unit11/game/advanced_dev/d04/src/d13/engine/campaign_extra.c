#include "campaign_extra.h"
#include "actor_target_index.h"
#include "native_bullet_contacts.h"
#include "../d17/extra_transforms.h"
#include "../d26/shared_gauge.h"
#include "campaign_stage5.h"
#include "campaign_stage2.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include "extra_anm_geometry.inc"
#include "secondary_damage.h"

typedef struct {unsigned generation,parent,parent_generation,linked,seen;unsigned damage_tick;int bomb_hit;int damage_accumulator,special_script,sprite_script,sprite_bank,anm_bank,hide_primary,no_damage_during_stop;float sprite_width,sprite_height;} ActorHost;
struct CampaignExtra {
 rxp_state program;
 rxbt_pool bullets;
 rxh_state timeline;
 rxm_state message;
 Game *game;
 ActorHost actor[RXP_ACTORS];
 ActorTargetIndex target_index;
 CampaignExtraVisual visual;
 unsigned local_tick,previous_fire,last_misses;
 int time_stop,spell_timed_out,error,laser_item_state,hide_spell_ui,showcase;int shake_timer,pulse_timer;float shake_fraction,pulse_fraction;
};
static int host_event(void *,const rxp_event *);
typedef struct {CampaignExtra *stage;CampaignContactView view;} BulletContacts;
static int bullet_visit(void *,rxbt_pool*,unsigned);
static void laser_probe(void *,const rl_rect *);
static int message_effect(void *,unsigned,int);
static int lastspell_query(void*v,int*out){CampaignExtra*s=v;*out=0;s->game->lastspell_state=*out;return *out==0||*out==2;}
static int fail(CampaignExtra*s){s->error=1;s->game->status=3;return 0;}
static int random_angle(void*v,float*out){*out=rbt_rng_angle(&((CampaignExtra*)v)->game->source_rng);return 1;}
static int random_unit(void*v,float*out){*out=rbt_rng_unit(&((CampaignExtra*)v)->game->source_rng);return 1;}
static int random_u16(void*v,unsigned*out){*out=rbt_rng_u16(&((CampaignExtra*)v)->game->source_rng);return 1;}
static int random_bounded(void*v,unsigned n,unsigned*out){if(!n)return 0;*out=rbt_rng_bounded(&((CampaignExtra*)v)->game->source_rng,n);return 1;}
static RiPlayer player(const CampaignExtra*s){const Game*g=s->game;return (RiPlayer){.x=g->x,.y=g->y,.focus=g->focus,.shot_timer=g->shot_timer,.dying=g->player_state==2,.spawning=g->player_state==1,.spell_active=s->program.source_spell_id>=0,.extreme_human=rca_extreme_human(&g->gauge),.item_time_orb_mode=g->item_time_orb_mode,.shot_type=0,.graze=g->gauge.graze_stage};}
static int item(CampaignExtra*s,int type,int state,float x,float y){RiPlayer p=player(s);ri_spawn(&s->game->items,type,state,x,y,&p);return !s->game->items.error||fail(s);}
static int drop(CampaignExtra*s,int type,int power,int points,float x,float y){RiPlayer p=player(s);return ri_drop_enemy(&s->game->items,type,power,points,0,x,y,&p)||fail(s);}
static int scatter(void*v,RcaVec p,float radius,int state){CampaignExtra*s=v;float r=rbt_rng_unit(&s->game->source_rng)*radius,a=rbt_rng_angle(&s->game->source_rng);return item(s,RI_TIME,state,p.x+cosf(a)*r,p.y+sinf(a)*r);}
static int direct(void*v,RcaVec p,int state){return item(v,RI_TIME,state,p.x,p.y);}
static void invulnerable(Game*g,int ticks){if(g->player_state==0){g->player_state=3;campaign_core_player_timer_set(g,ticks);g->invuln=ticks;}}
static int clear(CampaignExtra*s,int mode,int despawn){s->game->cleared_bullets+=campaign_core_clear(s->game,mode,despawn);return !s->game->status;}
static void mark_nonboss(CampaignExtra*s){if(!rxp_kill_nonboss(&s->program))fail(s);for(unsigned i=0;i<RXP_ACTORS;i++)if(!s->program.actors[i].linked)s->actor[i].linked=0;}
/* Track attachment ownership separately: VM detaches immediately before its
   control callback. Generation ordering is source insertion order, not slot order. */
static int chain(CampaignExtra*s,rxp_actor*p,int rewards){unsigned ids[RXP_ACTORS],n=0;Game*g=s->game;
 for(unsigned i=0;i<RXP_ACTORS;i++){ActorHost*m=&s->actor[i];if(m->linked&&m->parent==p->id&&m->parent_generation==p->generation&&s->program.actors[i].active)ids[n++]=i;}
 for(unsigned i=1;i<n;i++){unsigned id=ids[i],j=i;while(j&&s->actor[ids[j-1]].generation>s->actor[id].generation){ids[j]=ids[j-1];j--;}ids[j]=id;}
 RcaChain c={(int)n,0,g->special_bomb,p->boss_slot>=0};
 for(unsigned i=0;i<n;i++){rxp_actor*a=&s->program.actors[ids[i]];ActorHost*m=&s->actor[ids[i]];m->linked=0;if(a->inherited_offset)a->motion.offset=p->motion.position;a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
  if(rewards){if(!rca_chain_child(&c,(RcaVec){a->motion.world.x,a->motion.world.y},&g->cancels,scatter,s))return fail(s);if(!s->program.boss_present||s->program.source_spell_id>=0)if(!drop(s,RI_POINT_SMALL,a->power_drop_count,a->point_drop_count,a->motion.world.x,a->motion.world.y))return 0;}
  a->item_drop=-2;a->power_drop_count=a->point_drop_count=0;
 }
 if(rewards&&n)g->items.gauge_suppression_fraction=0;
 if(rewards&&n&&!rca_chain_parent((int)n,(RcaVec){p->motion.world.x,p->motion.world.y},&g->cancels,scatter,s,&g->items.gauge_suppression_timer))return fail(s);
 ActorHost*pm=&s->actor[p->id];if(rewards&&pm->linked){g->items.gauge_suppression_fraction=0;g->gauge_ramp_fraction=g->gauge_delay_fraction=0;if(!rca_chain_attached(&g->gauge,(RcaVec){p->motion.world.x,p->motion.world.y},direct,s,&g->items.gauge_suppression_timer))return fail(s);p->item_drop=-2;pm->linked=0;}
 return 1;
}
static int control(CampaignExtra*s,const rxp_event*e){Game*g=s->game;rxp_actor*a=&s->program.actors[e->actor];
 s->visual.last_control_kind=e->control.kind;if((unsigned)e->control.kind<9)++s->visual.control_counts[e->control.kind];if(e->control.kind==RBC_DEATH||e->control.kind==RBC_TIMEOUT||e->control.kind==RBC_LIFE_TRANSITION){s->visual.last_phase_outcome=e->control.kind;s->visual.last_phase_sub=e->sub;s->visual.last_phase_tick=g->tick;}
 campaign_core_phase_outcome(g,&e->control);
 switch(e->control.kind){
 case RBC_START_SPELL:campaign_core_spell_history_begin(g,e->control.spell_id);campaign_core_bomb_spell_start(g);s->program.capture_state=1;s->spell_timed_out=0;if(!ri_spell_clock_start_bonus(&g->spell_clock,&g->items,a->control.timer_limit,a->motion.position.x,a->motion.position.y,(unsigned)e->integer_args[2],a->timeout_spell))return fail(s);s->program.spell_timer_frames=g->spell_clock.time_remaining;return clear(s,1,0);
 case RBC_END_SPELL:s->visual.darkness_alpha=0;if(e->control.spell_id<0)return 1;campaign_core_spell_history_end(g,s->program.capture_state>0&&!s->spell_timed_out);if(!ri_spell_clock_end(&g->spell_clock,&g->items,s->program.capture_state>0,s->spell_timed_out,a->timeout_spell))return fail(s);s->program.captured_spellcards=(int)g->items.run_captures;if(!s->program.capture_state)s->time_stop=0;if(!s->spell_timed_out){if(!clear(s,1,1))return 0;mark_nonboss(s);}invulnerable(g,70);return 1;
 case RBC_LIFE_TRANSITION:if(!chain(s,a,1))return 0;invulnerable(g,70);return 1;
 case RBC_TIMEOUT:if(!a->timeout_spell){g->items.spell_bonus_progress=0;g->spell_clock.capture_valid=0;}s->spell_timed_out=!a->timeout_spell;if(!chain(s,a,1)||(!a->timeout_spell&&!clear(s,4,0)))return 0;invulnerable(g,70);return 1;
 case RBC_DEATH:
  campaign_feedback_death(g,a->id,a->generation,a->motion.world.x,a->motion.world.y,a->boss_slot>=0,a->youkai_aligned,a->control.death_mode,a->suppress_death_effects);
  if(!chain(s,a,1))return 0;rca_gauge_add(&g->gauge,g->focus?200:-200,0);
  if(a->control.death_mode==3){a->pause_timer=0;s->time_stop=0;invulnerable(g,90);}else{
   if(a->control.death_mode==0||a->control.death_mode==1)g->items.score+=a->score;
   RiPlayer rp=player(s);ActorHost*mh=&s->actor[a->id];int bombdrop=mh->damage_tick==g->tick?mh->bomb_hit:campaign_core_bomb_active(g);if(!ri_drop_enemy(&g->items,a->item_drop,a->power_drop_count,a->point_drop_count,bombdrop,a->motion.world.x,a->motion.world.y,&rp))return fail(s);a->power_drop_count=a->point_drop_count=0;
   if(a->boss_slot>=0&&s->program.source_spell_id<0){if(!clear(s,1,1))return 0;mark_nonboss(s);}
  }
  if(rca_death_orbs(&g->gauge,a->suppress_death_effects)&&!item(s,RI_TIME,RI_AUTOCOLLECT,a->motion.world.x,a->motion.world.y))return 0;
  g->kills++;g->last_kill_x=a->motion.world.x;g->last_kill_y=a->motion.world.y;g->last_kill_tick=g->tick;return 1;
 default:return fail(s);
 }
}
static int host_event(void*v,const rxp_event*e){CampaignExtra*s=v;Game*g=s->game;if(!e||e->actor>=RXP_ACTORS||s->error)return 0;ActorHost*m=&s->actor[e->actor];rxp_actor*a=&s->program.actors[e->actor];if(a->generation!=e->generation)return fail(s);
 switch(e->kind){
 case RXP_SHOT:{rb_status r=campaign_extra_emit(g,&e->shot,&e->transforms,e->origin);return r==RB_OK||r==RB_POOL_CLIPPED;}
 case RXP_FAMILIAR_SPAWN:cti_birth(&s->target_index,e->actor,e->generation);campaign_feedback_target(g,a->id,a->generation,a->motion.world.x,a->motion.world.y,a->boss_slot>=0,a->youkai_aligned);memset(m,0,sizeof*m);m->generation=e->generation;m->damage_accumulator=40;m->sprite_script=m->special_script=-1;return 1;
 case RXP_FAMILIAR_READY:m->linked=a->linked;m->parent=a->parent;m->parent_generation=a->parent_generation;return 1;
 case RXP_FAMILIAR_REMOVE:
  if(!chain(s,a,0))return 0;
  if(a->suppress_death_effects)rca_gauge_add(&g->gauge,g->focus?200:-200,0);
  m->linked=0;ot_remove(&g->option,e->generation);if(e->reason!=RXP_REMOVE_DEATH)g->withdrawals++;return 1;
 case RXP_CONTROL:return control(s,e);
 case RXP_LASER:return 1;
 
 case RXP_HOST_EFFECT:
  if(s->visual.effect_count>=64)return fail(s);s->visual.effects[s->visual.effect_count++]=*e;s->visual.last_effect=*e;++s->visual.visual_events;++g->presentation_events;
  switch((int)e->args[0]){
   case 13:s->visual.background_tint=0xffc03030u;return 1;
   case 15:s->visual.shake_remaining=60;s->shake_timer=0;s->shake_fraction=0;return 1;
   case 16:for(unsigned i=0;i<RB_CAPACITY;i++){rb_bullet*b=&s->bullets.base.bullets[i];if(b->state&&(b->flags&0x100000u)&&!rxp_marked_bullet(&s->program,e->actor,b->position))return fail(s);}return 1;
   case 17:s->visual.pulse_remaining=180;s->pulse_timer=0;s->pulse_fraction=0;s->visual.pulse_alpha=0;return 1;
   case 18:g->frame_scale=s->program.frame_scale;return rst_rate_valid(g->frame_scale)||fail(s);
   case 22:return 1; /* Resurrection replacement presentation is explicit event. */
   case 23:s->hide_spell_ui=1;return 1;
   case 24:return 1; /* VM has synchronously read the real run capture ledger and assigned iv0. */
   case 31:return item(s,campaign_core_bomb_active(g)?RI_BOMB:RI_EXTEND,RI_DEFAULT,a->motion.position.x,a->motion.position.y);
   default:return fail(s);
  }
 case RXP_PRESENTATION:
  if(s->visual.presentation_count>=1024)return fail(s);
  {CampaignExtraPresentation *p=&s->visual.presentation[s->visual.presentation_count++];p->actor=e->actor;p->generation=e->generation;p->opcode=e->opcode;p->argc=e->argc;p->origin=e->origin;memcpy(p->args,e->args,sizeof p->args);}
  ++s->visual.visual_events;++g->presentation_events;
  switch(e->opcode){
  case 155:g->items.spell_bonus_limit=99999990u;g->spell_clock.timeout_spell=a->timeout_spell;return 1;
  case 184:g->items.spell_bonus_disabled=((int)e->args[0])&1;return 1;
  case 112:return clear(s,1,0);
  case 141:return item(s,(int)e->args[0],RI_DEFAULT,a->motion.position.x,a->motion.position.y);
  case 142:case 168:{RiPlayer p=player(s);return ri_script_drop(&g->items,(int)e->args[0],e->opcode==168,e->origin.x,e->origin.y,&p)||fail(s);}
  case 54:case 55:case 58:case 59:{
   int index=(int)e->args[0],alternate=e->opcode==58||e->opcode==59;const float(*stage_dims)[2]=extra_stage_dimensions;unsigned stage_count=sizeof(extra_stage_dimensions)/sizeof(*extra_stage_dimensions);
   int count=e->opcode==55||e->opcode==59?6:1;
   if(index<0||index+count>(int)(alternate?stage_count:sizeof(extra_common_dimensions)/sizeof(extra_common_dimensions[0])))return fail(s);
   /* Every reachable Sprite op, including interrupt branches, is literal and
      uniform-size for these scripts. Sequence ranges crossing common48 would
      need movement-selection tracking; none occurs in stage3 facts. */
   if(!alternate&&count>1&&index<=48&&index+count>48)return fail(s);
   const float (*dims)[2]=alternate?stage_dims:extra_common_dimensions;
   for(int q=1;q<(count==6?5:count);q++)if(dims[index+q][0]!=dims[index][0]||dims[index+q][1]!=dims[index][1])return fail(s);
   m->special_script=count==6?index+5:-1;m->sprite_script=index;m->sprite_bank=alternate;m->anm_bank=alternate;m->sprite_width=dims[index][0];m->sprite_height=dims[index][1];return 1;}

  case 95:for(unsigned i=0;i<RXP_ACTORS;i++)if(!s->program.actors[i].linked)s->actor[i].linked=0;return 1;
  case 183:m->no_damage_during_stop=((int)e->args[0]&1);return 1;
  case 176:s->time_stop=1;return 1;
  case 57:m->anm_bank=0;return 1;
  case 61:m->anm_bank=1;return 1;
  case 62:{if(m->special_script<0)return fail(s);const float(*d)[2]=m->anm_bank?extra_stage_dimensions:extra_common_dimensions;m->sprite_script=m->special_script;m->sprite_width=d[m->sprite_script][0];m->sprite_height=d[m->sprite_script][1];return 1;}
  case 181:if((int8_t)(uint8_t)g->clock_time<12)++g->clock_time;return 1;
  case 162:return clear(s,4,0);
  case 78:return 1;
  case 182:case 180:case 174:case 179:case 147:case 157:case 159:case 165:case 77:case 79:case 80:case 81:case 83:case 124:case 127:case 128:case 139:case 140:case 144:case 145:case 148:case 158:case 173:case 175:return 1;
  default:return fail(s);
  }
 default:return fail(s);
 }
}
static int message_effect(void*v,unsigned op,int value){CampaignExtra*s=v;Game*g=s->game;s->visual.last_message_opcode=(int)op;s->visual.last_message_value=value;++s->visual.message_events;
 if(op==256){if(!clear(s,1,0))return 0;mark_nonboss(s);ri_autocollect(&g->items);++g->dialogue_started;return 1;}
 if(op==257){ri_autocollect(&g->items);return 1;}
 if(op==11){g->ending_started=1;return 1;}
 if(op==9){int start=g->clock_time*30+660;if(g->clock_time<0||g->clock_time>100)return fail(s);s->visual.result_power=g->items.power;s->visual.result_points=g->items.stage_point_items;s->visual.result_orbs=g->items.booked_orbs;s->visual.result_graze=g->gauge.graze_stage;campaign_core_result_start(g);g->exit.message1_started=1;return !g->status&&rbc_show_results(&g->exit,start,start);}
 switch(op){case 0:case 1:case 2:case 3:case 4:case 5:case 6:case 7:case 8:case 10:case 12:case 13:case 14:case 15:case 16:case 17:case 18:case 19:case 20:return 1;default:return fail(s);}
}
size_t campaign_extra_heap_bytes(void){return sizeof(CampaignExtra);}
size_t campaign_extra_memory_bytes(void){return sizeof(Game)+sizeof(CampaignExtra)+campaign_core_aux_memory_bytes();}
const CampaignExtraVisual*campaign_extra_visual(const Game*g){return g&&g->extra_stage?&g->extra_stage->visual:NULL;}
const rxp_state*campaign_extra_program(const Game*g){return g&&g->extra_stage?&g->extra_stage->program:NULL;}
const rxh_state*campaign_extra_timeline(const Game*g){return g&&g->extra_stage?&g->extra_stage->timeline:NULL;}
const rxm_state*campaign_extra_message(const Game*g){return g&&g->extra_stage?&g->extra_stage->message:NULL;}
int campaign_extra_shots_ready(const Game*g){return g&&g->extra_stage&&g->extra_stage->local_tick>=20;}
int campaign_extra_spell_active(const Game*g){return g&&g->extra_stage&&g->extra_stage->program.source_spell_id>=0;}
int campaign_extra_time_stop(const Game*g){return g&&g->extra_stage&&g->extra_stage->time_stop;}
void campaign_extra_invalidate_capture(Game*g){if(g){g->items.spell_bonus_progress=0;g->spell_clock.capture_valid=0;}if(g&&g->extra_stage)g->extra_stage->program.capture_state=0;}
int campaign_extra_boss_present(const Game*g){return g&&g->extra_stage&&g->extra_stage->program.boss_present;}
void campaign_extra_force_dissolve(Game*g,int finished){if(!g||!g->extra_stage)return;CampaignExtra*s=g->extra_stage;if(finished)s->time_stop=0;s->program.capture_state=0;for(unsigned i=0;i<RXP_ACTORS;i++){rxp_actor*a=&s->program.actors[i];if(a->active&&a->boss_slot>=0){if(finished){a->pause_timer=0;a->hp=0;}else a->accepts_damage=0;}}}
static unsigned actor_target_slot(const CampaignExtra*s,unsigned id){
 _Static_assert(RXP_ACTORS<=UINT16_MAX,"actor slot hint must fit");
 unsigned cached=cti_slot(&s->target_index,id);
 if(cached&&cached<=RXP_ACTORS){const rxp_actor*a=&s->program.actors[cached-1];if(a->active&&a->generation==id)return cached-1;}
 for(unsigned i=0;i<RXP_ACTORS;i++)if(s->program.actors[i].active&&s->program.actors[i].generation==id)return i;
 return RXP_ACTORS;
}
OtEnemy campaign_extra_target(const Game*g,unsigned id){OtEnemy out={0};if(!g||!g->extra_stage||!id)return out;const CampaignExtra*s=g->extra_stage;unsigned i=actor_target_slot(s,id);if(i<RXP_ACTORS){const rxp_actor*a=&s->program.actors[i];const ActorHost*m=&s->actor[i];out=(OtEnemy){.id=id,.position={a->motion.position.x,a->motion.position.y},.world={a->motion.world.x,a->motion.world.y},.active=1,.attached=a->linked,.eligibility_known=1,.no_sprite=a->no_sprite||m->sprite_script<0,.hide_primary=m->hide_primary,.youkai_aligned=a->youkai_aligned,.no_damage_during_stop=m->no_damage_during_stop,.accepts_damage=a->accepts_damage};}return out;}
static int pre_callbacks(void*v,const rxp_actor*a){CampaignExtra*s=v;ActorHost*m=&s->actor[a->id];if(a->no_sprite)return 1;if(m->sprite_script<0)return 1;
 float x=a->motion.world.x,y=a->motion.world.y,w=m->sprite_width,h=m->sprite_height;
 if(!isfinite(w)||!isfinite(h)||w<=0||h<=0)return -1;
 int inside=x+w*.5f>=0&&x-w*.5f<=384&&y+h*.5f>=0&&y-h*.5f<=448;
 if(inside)m->seen=1;else if(m->seen&&!a->allow_offscreen)return 0;return 1;
}
typedef struct {CampaignExtra*s;rxp_actor*a;ActorHost*m;} DamageContext;
static int damage_query(void*v,float width,float height,int*bomb_hit){DamageContext*c=v;CampaignExtra*s=c->s;Game*g=s->game;rxp_actor*a=c->a;ActorHost*m=c->m;if(!campaign_core_damage_ticked(g))return 0;*bomb_hit=0;int total=0;
 for(unsigned i=0;i<BD_POOL_CAPACITY;i++){BdShot*q=&g->shots[i];if(q->state!=1)continue;if(fabsf(g->shot_x[i]-a->motion.world.x)<=width/2+q->spec->width/2&&fabsf(g->shot_y[i]-a->motion.world.y)<=height/2+q->spec->height/2){int n=rca_damage_drain(&g->gauge,&m->damage_accumulator,g->shot_extreme[i]);if(n<0)return -1;while(n--)if(!item(s,RI_TIME,RI_TIME_RISING,g->shot_x[i],g->shot_y[i]))return -1;total+=bd_contact(q,campaign_core_bomb_active(g));campaign_core_shot_contact(g,i,a->motion.world.y);g->hit_contacts++;}}
 if(!rca_damage_end(&m->damage_accumulator,total))return -1;total+=campaign_core_bomb_damage(g,a->motion.world.x,a->motion.world.y,width,height,1,bomb_hit);return g->status?-1:bd_gauge_damage(total,rca_extreme_youkai(&g->gauge));
}
static int damage(void*v,const rxp_actor*view){CampaignExtra*s=v;Game*g=s->game;rxp_actor*a=&s->program.actors[view->id];ActorHost*m=&s->actor[a->id];int boss=a->boss_slot>=0;campaign_feedback_target(g,a->id,a->generation,a->motion.world.x,a->motion.world.y,boss,a->youkai_aligned);m->damage_tick=g->tick;m->bomb_hit=campaign_core_bomb_active(g);
 if(a->no_sprite||m->sprite_script<0||m->hide_primary||a->youkai_aligned||(m->no_damage_during_stop&&campaign_core_bomb_active(g)))return 0;
 if(a->collision&&!a->linked&&g->player_state==0&&fabsf(a->motion.world.x-g->x)<=a->hitbox.x/3+.825f&&fabsf(a->motion.world.y-g->y)<=a->hitbox.y/3+.825f){campaign_core_miss(g);if(!boss)a->hp=0;}
 DamageContext query={s,a,m};CampaignSecondaryDamage result;if(!campaign_secondary_damage(&result,1,a->accepts_damage,s->program.source_spell_id>=0,a->linked,campaign_core_bomb_active(g),0,a->hitbox.x,a->hitbox.y,a->secondary_hitbox.x,a->secondary_hitbox.y,damage_query,&query))return -1;
 int total=result.damage,bomb_hit=result.bomb_hit;m->bomb_hit=bomb_hit;if(total>0)g->items.score+=10*((total>70?70:total)/5);int loss=bd_enemy_hp_loss(total,a->damageable,s->program.source_spell_id>=0,bomb_hit,campaign_core_bomb_damage_enabled(g),a->linked,a->damage_reduction,boss);campaign_feedback_damage(g,total,loss,a->hp,s->program.source_spell_id>=0,a->life_threshold,4);if(total&&a->damage_reduction)g->shield_hits++;
 if(a->accepts_damage){if(boss){if(!g->homing_boss_valid||fabsf(g->homing_x-g->x)>fabsf(a->motion.world.x-g->x)){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}g->homing_boss_valid=1;}else if(!g->homing_boss_valid&&g->homing_y<a->motion.world.y){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}}
 OtEnemy candidate=campaign_extra_target(g,a->generation),retained=campaign_extra_target(g,g->option.target);ot_candidate(&g->option,&candidate,&retained,g->x,campaign_core_bomb_active(g));
 if(loss){g->damage+=(unsigned)loss;if(a->linked&&a->parent<RXP_ACTORS){rxp_actor*p=&s->program.actors[a->parent];if(p->active&&p->generation==a->parent_generation){int threshold=0;for(unsigned j=0;j<4;j++)if(p->life_threshold[j]>threshold)threshold=p->life_threshold[j];int parent_loss=bd_parent_hp_loss(loss,campaign_core_bomb_active(g),p->damage_reduction,p->boss_slot>=0,p->hp,threshold);p->hp-=parent_loss;}}}
 return g->status?-1:loss;
}
int campaign_extra_begin(Game*g,size_t budget,int showcase){if(!g||g->tick||g->extra_stage||budget<campaign_extra_memory_bytes()||g->items.error)return 0;
 if(!showcase&&g->free_access&&!cp_extra_unlocked(&g->challenge_records,0))showcase=1;
 if(!showcase&&!cp_extra_unlocked(&g->challenge_records,0))return 0;
 if(g->stage2||g->stage3||g->stage4b||g->stage5||g->final_stage||g->lastword_stage)return 0;
 cp_records *saved=malloc(sizeof*saved);if(!saved)return 0;*saved=g->challenge_records;unsigned access=g->free_access;game_destroy(g);game_init(g);g->free_access=access;g->challenge_records=*saved;free(saved);if(g->status)return 0;
 if(!cp_run_begin(&g->challenge_records,&g->challenge_run,showcase?CP_DIRECT_SHOWCASE:CP_SOURCE_RULES,CP_GAME,0,4,0))return 0;
 if(!rrank_init(&g->rank_state,4))return 0;g->road.rank=g->rank_state.rank;g->source_rng.seed=0x1f21;g->clock_time=6;g->initial_life_count=2;g->items.difficulty=4;g->items.lives=2;g->items.bombs=3;g->items.power=0;g->items.score=0;g->items.point_value=300000;
 CampaignExtra*s=calloc(1,sizeof*s);if(!s)return 0;s->game=g;s->showcase=showcase!=0;rxbt_init(&s->bullets);campaign_core_setup_pool(g,&s->bullets.base);
 if(!rxp_init(&s->program,RXP_ROUTE_EXTRA,4,g->road.rank,host_event,random_angle,random_bounded,random_unit,random_u16,s)||!rxm_init(&s->message,message_effect,s)||!rxh_init(&s->timeline,&s->program,rxm_timeline_message,&s->message)){free(s);return 0;}
 s->program.lastspell_query=lastspell_query;s->program.lastspell_context=s;s->program.pre_callbacks=pre_callbacks;s->program.pre_callbacks_context=s;s->program.player=(rb_vec){192,384};s->program.capture_state=1;
 /* Persistent ledger/account values stay in place. Stage-only fields/pools reset.
    This deliberately preserves the core's synchronous full-power-clear callback. */
 memset(g->items.item,0,sizeof g->items.item);memset(g->items.item_cold,0,sizeof g->items.item_cold);ri_index_enable(&g->items);g->items.head=g->items.tail=-1;g->items.next_index=g->items.count=0;g->items.booked_orbs=g->items.total_orbs=g->items.pending_orbs=0;g->items.stage_point_items=0;g->items.gauge_delta=0;ri_set_gauge_suppression(&g->items,0);g->items.reward_active=g->items.reward_timer=0;g->items.spell_bonus_progress=0;g->items.drop_counter=rbt_rng_u16(&g->source_rng)%3;g->items.drop_schedule_index=rbt_rng_u16(&g->source_rng)%8;
 g->gauge.graze_stage=0;g->gauge.bomb=0;g->gauge.ramp=g->gauge.delay=0;g->gauge_ramp_fraction=g->gauge_delay_fraction=0;rca_cancel_init(&g->cancels);ri_spell_clock_init(&g->spell_clock);
 rbt2_clear_all_slots(&g->bullets);memset(g->shots,0,sizeof g->shots);memset(g->road.actors,0,sizeof g->road.actors);rr_index_enable(&g->road);memset(&g->schedule,0,sizeof g->schedule);memset(&g->exit,0,sizeof g->exit);
 g->endboss.stage_time_stop=0;g->endboss.boss.active=0;g->endboss.boss.spell_id=-1;g->midboss.boss.active=0;g->boss_kind=0;g->boss_id=0;g->extra_stage=s;rb_index_enable(&s->bullets.base);rl_index_enable(&s->program.lasers);g->stage=8;g->frame_scale=1;campaign_core_stage_rank_reset(g);g->source_stage_index=g->stage;g->status=0;g->stage_cleared=0;g->ending_started=0;g->dialogue_started=g->dialogue_finished=0;g->previous_advance=g->advance_pressed=0;g->special_bomb=g->special_bomb_timer=g->item_time_orb_mode=g->deathbomb_freeze=0;g->bullet_suppression=0;g->player_state=1;campaign_core_player_timer_set(g,120);g->death_timer=1;g->death_window=18;g->x=192;g->y=384;g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;g->focus=g->youkai=g->focus_frames=0;ot_init(&g->option);g->option_x=192;g->option_y=288;g->homing_x=g->homing_y=-999;g->homing_boss_valid=0;g->power=g->items.power;g->lives=g->items.lives;s->last_misses=g->misses;
 return 1;
}
void campaign_extra_destroy(Game*g){if(g){if(g->extra_stage){rl_index_forget(&g->extra_stage->program.lasers);rb_index_forget(&g->extra_stage->bullets.base);}free(g->extra_stage);g->extra_stage=NULL;}}
void campaign_extra_step(Game*g,Input in){if(g)campaign_feedback_begin(g);if(!g||g->status)return;if(g->stage!=8||!g->extra_stage){g->status=3;return;}CampaignExtra*s=g->extra_stage;if(s->error){g->status=3;return;}
 /* Priority3 effects observe pre-Enemy dt. EX18 updates subsequent phases live. */
 campaign_core_bomb_shake(g,s->visual.screen_effect_counter);
 if(s->visual.shake_remaining&&!g->deathbomb_freeze){rst_tick(&s->shake_timer,&s->shake_fraction,g->frame_scale);float t=s->shake_timer+s->shake_fraction;if(s->shake_timer>=60||g->tick<=1)s->visual.shake_remaining=0;else{float amp=16*(t<20?t/20:t<40?1:(60-t)/20);unsigned x=rbt_rng_bounded(&g->source_rng,3),y=rbt_rng_bounded(&g->source_rng,3);s->visual.shake_x=x==1?amp:x==2?-amp:0;s->visual.shake_y=y==1?amp:y==2?-amp:0;s->visual.shake_remaining=60-(unsigned)s->shake_timer;}}
 if(s->visual.pulse_remaining){if(s->visual.screen_effect_counter||s->pulse_timer>=180){s->visual.pulse_remaining=0;s->visual.pulse_alpha=0;}else{s->visual.pulse_alpha=255-(int)((s->pulse_timer+s->pulse_fraction)*255/180);rst_tick(&s->pulse_timer,&s->pulse_fraction,g->frame_scale);s->visual.pulse_remaining=s->pulse_timer<180?180-(unsigned)s->pulse_timer:1;}}
 int advance=in.fire&&!s->previous_fire;s->previous_fire=in.fire!=0;s->visual.laser_probe_count=s->visual.presentation_count=s->visual.effect_count=0;s->visual.background_tint=0;
 if(!rca_cancel_tick(&g->cancels)){fail(s);return;}campaign_core_bomb_player(g,&in,s->message.active);campaign_core_life(g);if(g->status)return;
 if(g->misses!=s->last_misses){campaign_extra_invalidate_capture(g);s->last_misses=g->misses;}
 if(g->player_state!=1&&g->player_state!=2){ot_focus(&g->option,in.focus);g->focus=g->option.focus;g->focus_frames=g->option.focus_frames;g->youkai=g->option.youkai;}
 in.dx=(in.dx>0)-(in.dx<0);in.dy=(in.dy>0)-(in.dy<0);
 if(g->player_state!=1&&g->player_state!=2&&!g->special_bomb){float speed=(g->focus?2:4)*g->frame_scale;if(in.dx&&in.dy)speed*=.7071067811865475f;g->x=fmaxf(8,fminf(376,g->x+in.dx*speed));g->y=fmaxf(16,fminf(432,g->y+in.dy*speed));}
 OtEnemy target=campaign_extra_target(g,g->option.target);if(g->player_state!=1&&g->player_state!=2)ot_update_dt(&g->option,(OtVec){g->x,g->y},g->shot_timer,in.fire,&target,g->frame_scale);g->option_x=g->option.position.x;g->option_y=g->option.position.y;g->option_vx=g->option.velocity.x;g->option_vy=g->option.velocity.y;
 if(in.fire&&!s->message.active&&g->player_state!=1&&g->player_state!=2&&!g->special_bomb&&g->shot_timer<0){g->shot_timer=0;g->shot_timer_fraction=0;g->shot_timer_previous=-999;}
 if(g->player_state!=1&&g->player_state!=2&&!rst_gauge_tick(&g->gauge,&g->gauge_ramp_fraction,&g->gauge_delay_fraction,s->message.active,g->focus_frames,g->shot_timer,g->focus,g->frame_scale)){fail(s);return;}
 g->power=g->items.power;Input shoot=in;if(s->message.active)shoot.fire=0;campaign_core_shots(g,shoot);if(g->status)return;
 s->program.captured_spellcards=(int)g->items.run_captures;s->program.spell_timer_frames=g->spell_clock.time_remaining;s->program.frame_scale=g->frame_scale;s->program.player=(rb_vec){g->x,g->y};s->program.player_youkaimode=g->youkai;s->program.bomb_active=campaign_core_bomb_active(g);s->program.player_state=g->player_state;s->program.lastspell_gate=0;g->lastspell_state=s->program.lastspell_gate;
 if(!g->deathbomb_freeze){campaign_core_enemy_begin(g,s->message.active);if(g->status)return;s->program.rank=g->road.rank;if(!rxh_timelines(&s->timeline)){fail(s);return;}g->homing_x=g->homing_y=-999;g->homing_boss_valid=0;for(unsigned i=0;i<RXP_ACTORS;i++){g->scan_slot=i;if(!rxp_tick_slot(&s->program,i,damage,s)){fail(s);return;}}campaign_core_enemy_end(g);}
 g->schedule.boss_present=s->program.boss_present;
 float bx=0,by=0;for(unsigned i=0;i<RXP_ACTORS;i++)if(s->program.actors[i].active&&s->program.actors[i].boss_slot>=0){bx=s->program.actors[i].motion.world.x;by=s->program.actors[i].motion.world.y;break;}
 g->spell_clock.capture_valid=s->program.capture_state>0;RiPlayer p=player(s);ri_spell_clock_update_dt(&g->spell_clock,&g->items,&p,bx,by,0,g->deathbomb_freeze,0,g->frame_scale);campaign_core_bomb_effects(g);ri_spell_effect_update_dt(&g->spell_clock,g->deathbomb_freeze,1,g->frame_scale);
 if(!g->deathbomb_freeze){ri_step_dt(&g->items,&p,g->frame_scale);rca_gauge_add(&g->gauge,g->items.gauge_delta,0);g->power=g->items.power;g->lives=g->items.lives;g->items.completeness|=RI_C_GAUGE|RI_C_DAMAGE|RI_C_GRAZE|RI_C_KILL|RI_C_FAMILIAR|RI_C_CANCEL|RI_C_DEATH|RI_C_SPELL;s->bullets.player=(rb_vec){g->x,g->y};s->bullets.player_valid=1;
  BulletContacts contacts={s,campaign_contact_view(g)};
  if(rxbt_step_visit(&s->bullets,g->frame_scale,0,bullet_visit,&contacts)!=RB_OK){fail(s);return;}if(!rxl_tick(&s->program.lasers,&s->program.laser_clock,g->frame_scale,laser_probe,s)){fail(s);return;}if(g->bullet_suppression>0)--g->bullet_suppression;
 }
 campaign_core_result_update(g);s->visual.result_bonus=g->result_bonus;if(!rxm_step_dt(&s->message,advance,in.advance!=0,g->player_state==2,g->frame_scale)){fail(s);return;}
 if(g->exit.results_started&&g->exit.display_timer<60)++g->exit.display_timer;
 if(s->message.end_stage){if(!cp_source_ending(&g->challenge_run,8)){fail(s);return;}g->stage_cleared=1;g->ending_started=1;g->status=4;g->exit.transition_state=2;g->exit.next_stage=0;s->visual.next_supervisor=6;}
 if(g->items.error||s->program.error||s->timeline.error||s->message.error){fail(s);return;}s->local_tick++;g->tick++;
}
int campaign_extra_host_wired(void){return 1;}

rb_pool *campaign_extra_pool(const Game*g){return g&&g->extra_stage?&g->extra_stage->bullets.base:NULL;}
rb_status campaign_extra_emit(Game*g,const rb_descriptor*d,const rbt_program*p,rb_vec origin){
 if(!g||!g->extra_stage)return RB_BAD_INPUT;
 rxbt_pool *pool=&g->extra_stage->bullets;uint32_t old[RB_CAPACITY/32];rb_index_capture(&pool->base,old);
 rb_status result=rxbt_emit(pool,d,p,origin,(rb_vec){g->x,g->y},g->frame_scale);
 for(unsigned i=rb_index_new_next(&pool->base,old,0,RB_CAPACITY);i<RB_CAPACITY;i=rb_index_new_next(&pool->base,old,i+1,RB_CAPACITY)){g->bullet_grazed[i]=0;g->spawn_cancel_latched[i]=0;g->bullet_despawn_calls[i]=0;g->bullet_identity[i]=pool->extra[i].sprite_generation;if(g->bullet_suppression&&!(pool->base.bullets[i].flags&4096))pool->base.bullets[i].state=5;}
 return result;
}
static void laser_item(void*v,rl_vec pos){CampaignExtra*s=v;item(s,RI_POINT_STAR,s->laser_item_state,pos.x,pos.y);}
unsigned campaign_extra_clear(Game*g,int mode,int despawn){
 if(!g||!g->extra_stage)return 0;CampaignExtra*s=g->extra_stage;unsigned count=0;int value=2000;
 for(unsigned k=0;k<RB_CAPACITY;k++){rb_bullet*b=&s->bullets.base.bullets[k];if(!b->state||(!despawn&&b->state==5))continue;
  int matched=rca_clear_cancel_managed(&g->cancels,(RcaVec){b->position.x,b->position.y},despawn?1:2,&g->shared_cancel_type);
  if(matched<0){fail(s);return count;}
  if(matched)item(s,g->shared_cancel_type,RI_AUTOCOLLECT,b->position.x,b->position.y);
  else if(despawn||mode!=4)item(s,RI_POINT_STAR,despawn?RI_AUTOCOLLECT:mode,b->position.x,b->position.y);
  if(despawn){g->items.score+=value;if(value<8000)value+=20;b->state=5;}
  else if(matched||mode!=4)rxbt_clear_slot(&s->bullets,k);else b->state=5;++count;
 }
 s->laser_item_state=despawn?RI_AUTOCOLLECT:mode;
 if(despawn)rl_despawn(&s->program.lasers,1,laser_item,s);else rl_clear(&s->program.lasers,mode,1,laser_item,s);
 g->bullet_suppression=10;s->bullets.suppression_frames=10;return count;
}
static int bullet_visit(void*v,rxbt_pool*pool,unsigned i){(void)pool;BulletContacts*c=v;CampaignExtra*s=c->stage;Game*g=s->game;rb_bullet*b=&s->bullets.base.bullets[i];if(!b->state||!s->bullets.extra[i].active_this_frame)return 1;
 rxbt_metrics metrics;if(!rxbt_slot_metrics(&s->bullets,i,&metrics))return fail(s);
 int inside=!(metrics.width/2.0f+b->position.x<0.0f||b->position.x-metrics.width/2.0f>384.0f||metrics.height/2.0f+b->position.y<0.0f||b->position.y-metrics.height/2.0f>448.0f);
 int cull=rxbt_should_cull(&s->bullets,i,inside);if(cull<0)return fail(s);if(cull){rxbt_release(&s->bullets,i);return 1;}
 unsigned serial=b->age,prior_state=b->state;if(prior_state!=1)b->state=1;
 unsigned age=s->bullets.extra[i].collision_age<0?0u:(unsigned)s->bullets.extra[i].collision_age;int result;
 if(campaign_contact_outside(&c->view,b,metrics.collision_x,metrics.collision_y)){
  unsigned generation=s->bullets.extra[i].sprite_generation;
  if(g->bullet_identity[i]!=generation){g->bullet_identity[i]=generation;g->bullet_despawn_calls[i]=0;}
  result=g->status?-1:0;
 }else result=campaign_core_collision_at_age(g,i,b,s->bullets.extra[i].sprite_generation,0,metrics.collision_x,metrics.collision_y,age);
 if(prior_state==5)b->state=5;if(b->age!=serial)b->age=serial;
 if(result<0)return fail(s);if(result)rxbt_release(&s->bullets,i);return 1;
}
static void laser_probe(void*v,const rl_rect*rect){CampaignExtra*s=v;Game*g=s->game;
 if(s->visual.laser_probe_count>=RL_CAPACITY*3){fail(s);return;}s->visual.laser_probes[s->visual.laser_probe_count++]=*rect;
 rl_player_state state=g->player_state==0?RL_PLAYER_ALIVE:g->player_state==2?RL_PLAYER_DYING:g->player_state==1?RL_PLAYER_SPAWNING:RL_PLAYER_OTHER;
 rl_player p={{g->x,g->y},{.825f,.825f},state};rl_contact hit=rl_collide(rect,&p);
 if(hit.hit){s->visual.laser_hits++;campaign_core_miss(g);}
 if(hit.graze){campaign_core_rank_event(g,6);s->visual.laser_grazes++;RcaGrazeReward reward=rca_award_graze(&g->gauge,g->youkai,s->program.boss_present,s->program.source_spell_id>=0,1);g->items.score+=reward.score;for(int q=0;q<reward.apex_requests;q++)item(s,RI_TIME_APEX,RI_AUTOCOLLECT,g->x,g->y);}
}

unsigned campaign_extra_active_transforms(const Game*g){if(!g||!g->extra_stage)return 0;unsigned n=0;for(unsigned i=0;i<RB_CAPACITY;i++)if(g->extra_stage->bullets.base.bullets[i].state&&g->extra_stage->bullets.transforms[i].active)n++;return n;}

int campaign_extra_geometry(const Game*g,unsigned slot,CampaignExtraGeometry*out){if(!g||!g->extra_stage||slot>=RXP_ACTORS||!out)return 0;const ActorHost*m=&g->extra_stage->actor[slot];*out=(CampaignExtraGeometry){m->sprite_script,m->sprite_bank,m->sprite_width,m->sprite_height};return 1;}

int campaign_extra_bullet_visual(const Game*g,unsigned slot,CampaignExtraBulletVisual*out){if(!g||!g->extra_stage||!out||slot>=RB_CAPACITY)return 0;const rxbt_pool*p=&g->extra_stage->bullets;rxbt_metrics m;if(!p->base.bullets[slot].state||!rxbt_slot_metrics(p,slot,&m))return 0;*out=(CampaignExtraBulletVisual){0,0,0,0,255,0,m.width,m.height};return 1;}

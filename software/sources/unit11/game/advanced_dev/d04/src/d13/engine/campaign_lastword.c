#include "campaign_lastword.h"
#include "actor_target_index.h"
#ifdef LWPACK_OWNED_BOARD3
#include "../d21/lwpack_owned.h"
#endif
#ifdef CAMPAIGN_LASTWORD_TESTING
#error Ordinary practice source candidate forbids test immunity builds
#endif
#include "../d21/lastword_transforms.h"
#include "../d26/shared_gauge.h"
#include "campaign_stage5.h"
#include "campaign_stage2.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include "lastword_anm_geometry.inc"
#include "secondary_damage.h"

#ifdef CAMPAIGN_LASTWORD_TESTING
/* Test-only collision immunity does not pause ECL; absent from production build. */
static int lastword_fixture_immunity;
static unsigned lastword_fixture_event_count[8],lastword_fixture_op[256],lastword_fixture_ex[64];
#else
#define lastword_fixture_immunity 0
#endif

typedef struct {unsigned generation,parent,parent_generation,linked,seen;int sprite_timer;float sprite_fraction;unsigned damage_tick;int bomb_hit;int damage_accumulator,special_script,sprite_script,sprite_bank,hide_primary,no_damage_during_stop;float sprite_width,sprite_height;rb_vec trail[96];} ActorHost;
typedef struct {int type,timer,duration,repeat;float fraction;unsigned color;} LwScreenEffect;
struct CampaignLastword {
#ifdef LWPACK_OWNED_BOARD3
 lwpack_owner*decoded;
#endif
 rwp_state program;
 rwbt_pool bullets;
 rwh_state timeline;

 Game *game;
 LwScreenEffect screen[64];unsigned screen_count;
 ActorHost actor[RWP_ACTORS];
 ActorTargetIndex target_index;
 CampaignLastwordVisual visual;
 unsigned local_tick,previous_fire,last_misses;
 unsigned attempts,captures;int time_stop,spell_timed_out,error,laser_item_state,hide_spell_ui,showcase;int shake_timer,pulse_timer;float shake_fraction,pulse_fraction;
};
/* Movement, life and cancel creation finish before this native bullet scan.
 * Its callbacks can award items or mark a miss, but do not move the player or
 * create cancel regions. Keep this view local to one scan, including fallback. */
typedef struct {CampaignLastword *stage;float left,top,right,bottom;int empty;} BulletContacts;
static BulletContacts bullet_contacts(CampaignLastword*s){
 Game*g=s->game;BulletContacts c={.stage=s};
 if(isfinite(g->x)&&isfinite(g->y)&&rca_cancel_empty_managed(&g->cancels)){
  c.left=g->x-1.4f;c.top=g->y-1.4f;c.right=g->x+1.4f;c.bottom=g->y+1.4f;c.empty=1;
 }return c;
}
static int host_event(void *,const rwp_event *);
static int bullet_visit(void *,rwbt_pool*,unsigned);
static void laser_probe(void *,const rl_rect *);

static int lastspell_query(void*v,int*out){CampaignLastword*s=v;*out=0;s->game->lastspell_state=*out;return *out==0||*out==2;}
static int fail(CampaignLastword*s){s->error=1;s->game->status=3;return 0;}
static int screen_spawn(CampaignLastword*s,int type,int duration,int repeat,unsigned color){if(s->screen_count>=64)return fail(s);s->screen[s->screen_count++]=(LwScreenEffect){type,0,duration,repeat,0,color};return 1;}
static int screen_step(CampaignLastword*s){Game*g=s->game;unsigned out=0;int alpha=0;s->visual.shake_remaining=s->visual.pulse_remaining=0;
 for(unsigned i=0;i<s->screen_count;i++){LwScreenEffect e=s->screen[i];int keep=1;
  if(e.type==1){int a=0;if(s->program.screen_effect_counter)keep=0;else{if(e.timer<e.duration){a=(int)(e.color>>24)-(int)((e.timer+e.fraction)*(e.color>>24)/e.duration);if(a<0)a=0;}else{if(--e.repeat<=0)keep=0;else{e.timer=0;e.fraction=0;}}if(keep&&!rwc_tick_parts(&e.timer,&e.fraction,g->frame_scale))return fail(s);}
   if(keep){alpha=255-(255-alpha)*(255-a)/255;s->visual.pulse_remaining+=(unsigned)((e.repeat-1)*e.duration+e.duration-e.timer+1);}
  }else if(e.type==2){if(g->tick<=1)keep=0;else if(!g->deathbomb_freeze&&!s->program.scripted_freeze){if(!rwc_tick_parts(&e.timer,&e.fraction,g->frame_scale))return fail(s);float t=e.timer+e.fraction;if(e.timer>=370)keep=0;else{float amount=4*(t<120?t/120:t<310?1:(370-t)/60);unsigned x=rbt_rng_bounded(&g->source_rng,3),y=rbt_rng_bounded(&g->source_rng,3);s->visual.shake_x=x==1?amount:x==2?-amount:0;s->visual.shake_y=y==1?amount:y==2?-amount:0;}}
   if(keep)s->visual.shake_remaining=370-(unsigned)e.timer;
  }else return fail(s);if(keep)s->screen[out++]=e;
 }
 s->screen_count=out;s->visual.pulse_alpha=alpha;return 1;
}
static int random_angle(void*v,float*out){*out=rbt_rng_angle(&((CampaignLastword*)v)->game->source_rng);return 1;}
static int random_unit(void*v,float*out){*out=rbt_rng_unit(&((CampaignLastword*)v)->game->source_rng);return 1;}
static int random_u16(void*v,unsigned*out){*out=rbt_rng_u16(&((CampaignLastword*)v)->game->source_rng);return 1;}
static int random_bounded(void*v,unsigned n,unsigned*out){if(!n)return 0;*out=rbt_rng_bounded(&((CampaignLastword*)v)->game->source_rng,n);return 1;}
static RiPlayer player(const CampaignLastword*s){const Game*g=s->game;return (RiPlayer){.x=g->x,.y=g->y,.focus=g->focus,.shot_timer=g->shot_timer,.dying=g->player_state==2,.spawning=g->player_state==1,.spell_active=s->program.source_spell_id>=0,.extreme_human=rca_extreme_human(&g->gauge),.item_time_orb_mode=g->item_time_orb_mode,.shot_type=0,.graze=g->gauge.graze_stage};}
static int item(CampaignLastword*s,int type,int state,float x,float y){RiPlayer p=player(s);ri_spawn(&s->game->items,type,state,x,y,&p);return !s->game->items.error||fail(s);}
static int drop(CampaignLastword*s,int type,int power,int points,float x,float y){RiPlayer p=player(s);return ri_drop_enemy(&s->game->items,type,power,points,0,x,y,&p)||fail(s);}
static int scatter(void*v,RcaVec p,float radius,int state){CampaignLastword*s=v;float r=rbt_rng_unit(&s->game->source_rng)*radius,a=rbt_rng_angle(&s->game->source_rng);return item(s,RI_TIME,state,p.x+cosf(a)*r,p.y+sinf(a)*r);}
static int direct(void*v,RcaVec p,int state){return item(v,RI_TIME,state,p.x,p.y);}
static void invulnerable(Game*g,int ticks){if(g->player_state==0){g->player_state=3;campaign_core_player_timer_set(g,ticks);g->invuln=ticks;}}
static int clear(CampaignLastword*s,int mode,int despawn){s->game->cleared_bullets+=campaign_core_clear(s->game,mode,despawn);return !s->game->status;}
static void mark_nonboss(CampaignLastword*s){if(!rwp_kill_nonboss(&s->program))fail(s);for(unsigned i=0;i<RWP_ACTORS;i++)if(!s->program.actors[i].linked)s->actor[i].linked=0;}
/* Track attachment ownership separately: VM detaches immediately before its
   control callback. Generation ordering is source insertion order, not slot order. */
static int chain(CampaignLastword*s,rwp_actor*p,int rewards){unsigned ids[RWP_ACTORS],n=0;Game*g=s->game;
 for(unsigned i=0;i<RWP_ACTORS;i++){ActorHost*m=&s->actor[i];if(m->linked&&m->parent==p->id&&m->parent_generation==p->generation&&s->program.actors[i].active)ids[n++]=i;}
 for(unsigned i=1;i<n;i++){unsigned id=ids[i],j=i;while(j&&s->actor[ids[j-1]].generation>s->actor[id].generation){ids[j]=ids[j-1];j--;}ids[j]=id;}
 RcaChain c={(int)n,0,g->special_bomb,p->boss_slot>=0};
 for(unsigned i=0;i<n;i++){rwp_actor*a=&s->program.actors[ids[i]];ActorHost*m=&s->actor[ids[i]];m->linked=0;if(a->inherited_offset)a->motion.offset=p->motion.position;a->motion.world=(rm_vec){a->motion.position.x+a->motion.offset.x,a->motion.position.y+a->motion.offset.y};
  if(rewards){if(!rca_chain_child(&c,(RcaVec){a->motion.world.x,a->motion.world.y},&g->cancels,scatter,s))return fail(s);if(!s->program.boss_present||s->program.source_spell_id>=0)if(!drop(s,RI_POINT_SMALL,a->power_drop_count,a->point_drop_count,a->motion.world.x,a->motion.world.y))return 0;}
  a->item_drop=-2;a->power_drop_count=a->point_drop_count=0;
 }
 if(rewards&&n)g->items.gauge_suppression_fraction=0;
 if(rewards&&n&&!rca_chain_parent((int)n,(RcaVec){p->motion.world.x,p->motion.world.y},&g->cancels,scatter,s,&g->items.gauge_suppression_timer))return fail(s);
 ActorHost*pm=&s->actor[p->id];if(rewards&&pm->linked){g->items.gauge_suppression_fraction=0;g->gauge_ramp_fraction=g->gauge_delay_fraction=0;if(!rca_chain_attached(&g->gauge,(RcaVec){p->motion.world.x,p->motion.world.y},direct,s,&g->items.gauge_suppression_timer))return fail(s);p->item_drop=-2;pm->linked=0;}
 return 1;
}
static int control(CampaignLastword*s,const rwp_event*e){Game*g=s->game;rwp_actor*a=&s->program.actors[e->actor];
 s->visual.last_control_kind=e->control.kind;if((unsigned)e->control.kind<9)++s->visual.control_counts[e->control.kind];if(e->control.kind==RBC_DEATH||e->control.kind==RBC_TIMEOUT||e->control.kind==RBC_LIFE_TRANSITION){s->visual.last_phase_outcome=e->control.kind;s->visual.last_phase_sub=e->sub;s->visual.last_phase_tick=g->tick;}
 campaign_core_phase_outcome(g,&e->control);
 switch(e->control.kind){
 case RBC_START_SPELL:campaign_core_spell_history_begin(g,e->control.spell_id);campaign_core_bomb_spell_start(g);s->program.capture_state=1;s->spell_timed_out=0;if(!ri_spell_clock_start_bonus(&g->spell_clock,&g->items,a->control.timer_limit,a->motion.position.x,a->motion.position.y,(unsigned)e->integer_args[2],a->timeout_spell))return fail(s);s->program.spell_timer_frames=g->spell_clock.time_remaining;return clear(s,1,0);
 case RBC_END_SPELL:s->visual.darkness_alpha=0;if(e->control.spell_id<0)return 1;campaign_core_spell_history_end(g,s->program.capture_state>0&&!s->spell_timed_out);if(!ri_spell_clock_end(&g->spell_clock,&g->items,s->program.capture_state>0,s->spell_timed_out,a->timeout_spell))return fail(s);s->program.captured_spellcards=(int)g->items.run_captures;if(s->program.outcome==RWP_OUTCOME_CAPTURED)++s->captures;if(!s->program.capture_state)s->time_stop=0;if(!s->spell_timed_out){if(!clear(s,1,1))return 0;mark_nonboss(s);}invulnerable(g,70);return 1;
 case RBC_LIFE_TRANSITION:if(!chain(s,a,1))return 0;invulnerable(g,70);return 1;
 case RBC_TIMEOUT:if(!a->timeout_spell){s->program.capture_state=0;g->items.spell_bonus_progress=0;g->spell_clock.capture_valid=0;}s->spell_timed_out=!a->timeout_spell;if(!chain(s,a,1)||(!a->timeout_spell&&!clear(s,4,0)))return 0;invulnerable(g,70);return 1;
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
static int host_event(void*v,const rwp_event*e){CampaignLastword*s=v;Game*g=s->game;if(!e||e->actor>=RWP_ACTORS||s->error)return 0;ActorHost*m=&s->actor[e->actor];rwp_actor*a=&s->program.actors[e->actor];if(a->generation!=e->generation)return fail(s);
#ifdef CAMPAIGN_LASTWORD_TESTING
 if((unsigned)e->kind<8)++lastword_fixture_event_count[e->kind];if(e->opcode<256)++lastword_fixture_op[e->opcode];if(e->kind==RWP_HOST_EFFECT&&(unsigned)e->integer_args[0]<64)++lastword_fixture_ex[e->integer_args[0]];
#endif
 switch(e->kind){
 case RWP_SHOT:{rb_status r=campaign_lastword_emit(g,&e->shot,&e->transforms,e->origin);return r==RB_OK||r==RB_POOL_CLIPPED;}
 case RWP_FAMILIAR_SPAWN:cti_birth(&s->target_index,e->actor,e->generation);campaign_feedback_target(g,a->id,a->generation,a->motion.world.x,a->motion.world.y,a->boss_slot>=0,a->youkai_aligned);memset(m,0,sizeof*m);m->generation=e->generation;m->damage_accumulator=40;m->sprite_script=m->special_script=-1;return 1;
 case RWP_FAMILIAR_READY:m->linked=a->linked;m->parent=a->parent;m->parent_generation=a->parent_generation;return 1;
 case RWP_FAMILIAR_REMOVE:
  if(!chain(s,a,0))return 0;
  if(a->suppress_death_effects)rca_gauge_add(&g->gauge,g->focus?200:-200,0);
  m->linked=0;ot_remove(&g->option,e->generation);if(e->reason!=RWP_REMOVE_DEATH)g->withdrawals++;return 1;
 case RWP_CONTROL:return control(s,e);
 case RWP_LASER:return 1;
 
 case RWP_HOST_EFFECT:
  if(s->visual.effect_count>=64)return fail(s);s->visual.effects[s->visual.effect_count++]=*e;s->visual.last_effect=*e;++s->visual.visual_events;++g->presentation_events;
  switch(e->integer_args[0]){
   case 0:s->visual.darkness_alpha=s->program.night_blindness_alpha;s->visual.darkness_radius=s->program.night_blindness_radius;return 1;
   case 1:return screen_spawn(s,1,60,1,0xffffffffu);
   case 10:return screen_spawn(s,1,30,5,0x40ffffffu)&&screen_spawn(s,2,4,1,0);
   case 5:s->visual.warp_barrier_stopped=1;return 1;
   case 13:s->visual.background_tint=0xffc03030u;return 1;
   case 18:case 28:case 29:g->frame_scale=s->program.frame_scale;return (isfinite(g->frame_scale)&&g->frame_scale>=0&&g->frame_scale<=1)||fail(s);
   case 23:s->hide_spell_ui=1;return 1;
   case 31:return item(s,campaign_core_bomb_active(g)?RI_BOMB:RI_EXTEND,RI_DEFAULT,a->motion.position.x,a->motion.position.y);
   /* Gameplay portions already executed by typed VM. Event remains renderer-visible. */
   case 30:s->visual.screen_effect_counter=s->program.screen_effect_counter;return 1;
   case 14:case 19:case 22:case 24:case 25:case 26:case 27:return 1;
   default:return fail(s);
  }

 case RWP_PRESENTATION:
  if(s->visual.presentation_count>=1024)return fail(s);
  {CampaignLastwordPresentation *p=&s->visual.presentation[s->visual.presentation_count++];p->actor=e->actor;p->generation=e->generation;p->opcode=e->opcode;p->argc=e->argc;p->origin=e->origin;memcpy(p->args,e->args,sizeof p->args);}
  ++s->visual.visual_events;++g->presentation_events;
  switch(e->opcode){
  case 155:g->items.spell_bonus_limit=99999990u;g->spell_clock.timeout_spell=a->timeout_spell;return 1;
  case 184:g->items.spell_bonus_disabled=e->integer_args[0]&1;return 1;
  case 142:case 168:{RiPlayer p=player(s);return ri_script_drop(&g->items,(int)e->args[0],e->opcode==168,e->origin.x,e->origin.y,&p)||fail(s);}
  case 54:case 55:case 58:case 59:{
   int index=e->integer_args[0],alternate=e->opcode==58||e->opcode==59;
   int count=e->opcode==55||e->opcode==59?6:1;
   const LwGeometryBank *bank=lw_geometry_bank(alternate?s->program.challenge->enemy_anm:"enemy.anm");
   if(!bank||index<0||index+count>(int)bank->count)return fail(s);
   for(int q=0;q<(count==6?5:count);q++)if(bank->dimensions[index+q][0]<=0||bank->dimensions[index+q][1]<=0||bank->dimensions[index+q][0]!=bank->dimensions[index][0]||bank->dimensions[index+q][1]!=bank->dimensions[index][1])return fail(s);
   m->special_script=count==6?index+5:-1;m->sprite_script=index;m->sprite_timer=0;m->sprite_fraction=0;if(!rwc_tick_parts(&m->sprite_timer,&m->sprite_fraction,s->program.frame_scale))return fail(s);m->sprite_bank=alternate;m->sprite_width=bank->dimensions[index][0];m->sprite_height=bank->dimensions[index][1];return 1;}


  case 95:for(unsigned i=0;i<RWP_ACTORS;i++)if(!s->program.actors[i].linked)s->actor[i].linked=0;return 1;
  case 183:m->no_damage_during_stop=e->integer_args[0]&1;return 1;
  case 176:return 1;
  case 62:{const LwGeometryBank*bank=lw_geometry_bank(m->sprite_bank?s->program.challenge->enemy_anm:"enemy.anm");if(!bank||m->special_script<0||(unsigned)m->special_script>=bank->count)return fail(s);m->sprite_script=m->special_script;m->sprite_width=bank->dimensions[m->sprite_script][0];m->sprite_height=bank->dimensions[m->sprite_script][1];return m->sprite_width>0&&m->sprite_height>0?1:fail(s);}
  case 181:if((int8_t)(uint8_t)g->clock_time<12)++g->clock_time;return 1;
  case 162:return clear(s,4,0);
  case 78:return 1;
  case 61:case 182:case 180:case 174:case 179:case 147:case 157:case 159:case 165:case 112:case 141:case 57:case 77:case 79:case 80:case 81:case 83:case 124:case 127:case 128:case 139:case 140:case 144:case 145:case 148:case 158:case 173:case 175:return 1;
  default:return fail(s);
  }
 default:return fail(s);
 }
}
size_t campaign_lastword_heap_bytes(void){return sizeof(CampaignLastword)
#ifdef LWPACK_OWNED_BOARD3
 +lwpack_owner_max_bytes()
#endif
 ;}
size_t campaign_lastword_memory_bytes(void){return sizeof(Game)+sizeof(CampaignLastword)+campaign_core_aux_memory_bytes()
#ifdef LWPACK_OWNED_BOARD3
 /* Retry storage includes the previous and next decoded views,
    together with the persistent records snapshot. */
 +2*lwpack_owner_max_bytes()+sizeof(cp_records)
#endif
 ;}
const CampaignLastwordVisual*campaign_lastword_visual(const Game*g){return g&&g->lastword_stage?&g->lastword_stage->visual:NULL;}
const rwp_state*campaign_lastword_program(const Game*g){return g&&g->lastword_stage?&g->lastword_stage->program:NULL;}
const rwh_state*campaign_lastword_timeline(const Game*g){return g&&g->lastword_stage?&g->lastword_stage->timeline:NULL;}

int campaign_lastword_shots_ready(const Game*g){return g&&g->lastword_stage&&g->lastword_stage->local_tick>=20&&!g->lastword_stage->program.player_shots_suppressed;}
int campaign_lastword_spell_active(const Game*g){return g&&g->lastword_stage&&g->lastword_stage->program.source_spell_id>=0;}
int campaign_lastword_time_stop(const Game*g){return g&&g->lastword_stage&&g->lastword_stage->program.death_dissolve_mode!=0;}
void campaign_lastword_invalidate_capture(Game*g){if(g){g->items.spell_bonus_progress=0;g->spell_clock.capture_valid=0;}if(g&&g->lastword_stage)g->lastword_stage->program.capture_state=0;}
int campaign_lastword_boss_present(const Game*g){return g&&g->lastword_stage&&g->lastword_stage->program.boss_present;}
void campaign_lastword_force_dissolve(Game*g,int finished){if(!g||!g->lastword_stage)return;CampaignLastword*s=g->lastword_stage;if(finished){if(!rwp_finish_failure(&s->program)||!screen_spawn(s,1,30,1,0xffffffffu))fail(s);}else if(!s->program.failure_pending&&!rwp_begin_failure(&s->program))fail(s);}
static unsigned actor_target_slot(const CampaignLastword*s,unsigned id){
 _Static_assert(RWP_ACTORS<=UINT16_MAX,"actor slot hint must fit");
 unsigned cached=cti_slot(&s->target_index,id);
 if(cached&&cached<=RWP_ACTORS){const rwp_actor*a=&s->program.actors[cached-1];if(a->active&&a->generation==id)return cached-1;}
 for(unsigned i=0;i<RWP_ACTORS;i++)if(s->program.actors[i].active&&s->program.actors[i].generation==id)return i;
 return RWP_ACTORS;
}
OtEnemy campaign_lastword_target(const Game*g,unsigned id){OtEnemy out={0};if(!g||!g->lastword_stage||!id)return out;const CampaignLastword*s=g->lastword_stage;unsigned i=actor_target_slot(s,id);if(i<RWP_ACTORS){const rwp_actor*a=&s->program.actors[i];const ActorHost*m=&s->actor[i];out=(OtEnemy){.id=id,.position={a->motion.position.x,a->motion.position.y},.world={a->motion.world.x,a->motion.world.y},.active=1,.attached=a->linked,.eligibility_known=1,.no_sprite=a->no_sprite||m->sprite_script<0,.hide_primary=m->hide_primary,.youkai_aligned=a->youkai_aligned,.no_damage_during_stop=m->no_damage_during_stop,.accepts_damage=a->accepts_damage};}return out;}
static int pre_callbacks(void*v,const rwp_actor*a){CampaignLastword*s=v;ActorHost*m=&s->actor[a->id];if(a->trail_flags){if(a->trail_history<1||a->trail_history>96)return -1;for(int i=a->trail_history-1;i>0;i--)m->trail[i]=m->trail[i-1];m->trail[0]=(rb_vec){a->motion.world.x,a->motion.world.y};}if(a->no_sprite)return 1;if(m->sprite_script<0)return 1;
 float x=a->motion.world.x,y=a->motion.world.y,w=m->sprite_width,h=m->sprite_height;
 if(!isfinite(w)||!isfinite(h)||w<=0||h<=0)return -1;
 int inside=x+w*.5f>=0&&x-w*.5f<=384&&y+h*.5f>=0&&y-h*.5f<=448;
 if(inside)m->seen=1;else if(m->seen&&!a->allow_offscreen){int tail_inside=0;if(a->trail_flags){rb_vec tail=m->trail[a->trail_history-1];tail_inside=tail.x+w*.5f>=0&&tail.x-w*.5f<=384&&tail.y+h*.5f>=0&&tail.y-h*.5f<=448;}if(!tail_inside)return 0;}return 1;
}
typedef struct {CampaignLastword*s;rwp_actor*a;ActorHost*m;} DamageContext;
static int damage_query(void*v,float width,float height,int*bomb_hit){DamageContext*c=v;CampaignLastword*s=c->s;Game*g=s->game;rwp_actor*a=c->a;ActorHost*m=c->m;if(!campaign_core_damage_ticked(g))return 0;*bomb_hit=0;int total=0;
 for(unsigned i=0;i<BD_POOL_CAPACITY;i++){BdShot*q=&g->shots[i];if(q->state!=1)continue;if(fabsf(g->shot_x[i]-a->motion.world.x)<=width/2+q->spec->width/2&&fabsf(g->shot_y[i]-a->motion.world.y)<=height/2+q->spec->height/2){int n=rca_damage_drain(&g->gauge,&m->damage_accumulator,g->shot_extreme[i]);if(n<0)return -1;while(n--)if(!item(s,RI_TIME,RI_TIME_RISING,g->shot_x[i],g->shot_y[i]))return -1;total+=bd_contact(q,campaign_core_bomb_active(g));campaign_core_shot_contact(g,i,a->motion.world.y);g->hit_contacts++;}}
 if(!rca_damage_end(&m->damage_accumulator,total))return -1;total+=campaign_core_bomb_damage(g,a->motion.world.x,a->motion.world.y,width,height,1,bomb_hit);return g->status?-1:bd_gauge_damage(total,rca_extreme_youkai(&g->gauge));
}
static int damage(void*v,const rwp_actor*view){CampaignLastword*s=v;Game*g=s->game;rwp_actor*a=&s->program.actors[view->id];ActorHost*m=&s->actor[a->id];int boss=a->boss_slot>=0;campaign_feedback_target(g,a->id,a->generation,a->motion.world.x,a->motion.world.y,boss,a->youkai_aligned);
 /* Youmu ANM script5: initial sprites12/13 are48x80; at time2 sprite14 becomes48x64. Source culls before this ANM update. */
 if(m->sprite_bank&&m->sprite_script==5&&!strcmp(s->program.challenge->enemy_anm,"stgenm_ym.anm")){if(m->sprite_timer>=2)m->sprite_height=64;if(m->sprite_timer>=404){m->sprite_timer=4;m->sprite_fraction=0;}if(!rwc_tick_parts(&m->sprite_timer,&m->sprite_fraction,g->frame_scale))return -1;}
 m->damage_tick=g->tick;m->bomb_hit=campaign_core_bomb_active(g);
 if(a->no_sprite||m->sprite_script<0||m->hide_primary||a->youkai_aligned||(m->no_damage_during_stop&&campaign_core_bomb_active(g)))return 0;
 if(!(lastword_fixture_immunity||g->stress_immunity)&&a->collision&&!a->linked&&g->player_state==0&&fabsf(a->motion.world.x-g->x)<=a->hitbox.x/3+.825f&&fabsf(a->motion.world.y-g->y)<=a->hitbox.y/3+.825f){campaign_core_miss(g);if(!boss)a->hp=0;}
 DamageContext query={s,a,m};CampaignSecondaryDamage result;if(!campaign_secondary_damage(&result,1,a->accepts_damage,s->program.source_spell_id>=0,a->linked,campaign_core_bomb_active(g),0,a->hitbox.x,a->hitbox.y,a->secondary_hitbox.x,a->secondary_hitbox.y,damage_query,&query))return -1;
 int total=result.damage,bomb_hit=result.bomb_hit;m->bomb_hit=bomb_hit;if(total>0)g->items.score+=10*((total>70?70:total)/5);int loss=bd_enemy_hp_loss(total,a->damageable,s->program.source_spell_id>=0,bomb_hit,campaign_core_bomb_damage_enabled(g),a->linked,a->damage_reduction,boss);campaign_feedback_damage(g,total,loss,a->hp,s->program.source_spell_id>=0,a->life_threshold,4);if(total&&a->damage_reduction)g->shield_hits++;
 if(a->accepts_damage){if(boss){if(!g->homing_boss_valid||fabsf(g->homing_x-g->x)>fabsf(a->motion.world.x-g->x)){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}g->homing_boss_valid=1;}else if(!g->homing_boss_valid&&g->homing_y<a->motion.world.y){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}}
 OtEnemy candidate=campaign_lastword_target(g,a->generation),retained=campaign_lastword_target(g,g->option.target);ot_candidate(&g->option,&candidate,&retained,g->x,campaign_core_bomb_active(g));
 if(loss){g->damage+=(unsigned)loss;if(a->linked&&a->parent<RWP_ACTORS){rwp_actor*p=&s->program.actors[a->parent];if(p->active&&p->generation==a->parent_generation){int threshold=0;for(unsigned j=0;j<4;j++)if(p->life_threshold[j]>threshold)threshold=p->life_threshold[j];int parent_loss=bd_parent_hp_loss(loss,campaign_core_bomb_active(g),p->damage_reduction,p->boss_slot>=0,p->hp,threshold);p->hp-=parent_loss;}}}
 return g->status?-1:loss;
}
int campaign_spell_practice_menu_unlocked(const cp_records*r){
 if(!cp_records_valid(r))return 0;
 for(int shot=0;shot<4;shot++)for(int d=0;d<4;d++)if(r->earned.with_retries[shot][d]&0x8000u)return 1;
 return 0;
}
int campaign_spell_practice_available(const cp_records*r,int id){
 if((id!=3&&id!=7&&id!=10)||!campaign_spell_practice_menu_unlocked(r))return 0;
 return r->earned.cards[id].game.attempts[12]||r->earned.cards[id].practice.attempts[12];
}
static int campaign_practice_begin_impl(Game*g,size_t budget,int id,int showcase,int ordinary
#ifdef LWPACK_OWNED_BOARD3
 ,lwpack_owner*prepared
#endif
 ){if(!g||g->status==3||!g->bombs||g->tick||g->lastword_stage||budget<campaign_lastword_memory_bytes()||g->items.error)return 0;
 if(!rwp_challenge(id))return 0;
 if(ordinary){if(showcase||((id!=3&&id!=7&&id!=10))||(!g->free_access&&!campaign_spell_practice_available(&g->challenge_records,id)))return 0;}
 else {if(id<205)return 0;if(!showcase&&g->free_access&&cp_lastword_reason(&g->challenge_records,id)!=0)showcase=1;
  if(!showcase&&cp_lastword_reason(&g->challenge_records,id)!=0)return 0;}
 if(!cp_run_begin(&g->challenge_records,&g->challenge_run,showcase?CP_DIRECT_SHOWCASE:CP_SOURCE_RULES,CP_SPELL_PRACTICE,0,1,0))return 0;
 if(g->stage2||g->stage3||g->stage4b||g->stage5||g->final_stage||g->extra_stage)return 0;
 if(!rrank_init(&g->rank_state,1))return 0;g->road.rank=g->rank_state.rank;if(!ordinary)g->source_rng.seed=0x1f21;g->clock_time=0;g->initial_life_count=8;g->items.difficulty=1;g->items.lives=8;g->items.bombs=3;g->items.power=ordinary?80:128;g->items.score=0;g->items.point_value=100000;
 CampaignLastword*s=calloc(1,sizeof*s);if(!s)return 0;s->game=g;s->showcase=showcase!=0;rwbt_init(&s->bullets);campaign_core_setup_pool(g,&s->bullets.base);
 int initialized;
#ifdef LWPACK_OWNED_BOARD3
 initialized=ordinary?rwp_init(&s->program,id,g->road.rank,host_event,random_angle,random_bounded,random_unit,random_u16,s):rwp_init_prepared(&s->program,lwpack_owner_challenge(prepared),g->road.rank,host_event,random_angle,random_bounded,random_unit,random_u16,s);
#else
 initialized=rwp_init(&s->program,id,g->road.rank,host_event,random_angle,random_bounded,random_unit,random_u16,s);
#endif
 if(!initialized||!rwp_bind_bullets(&s->program,&s->bullets)||!rwh_init(&s->timeline,&s->program)){free(s);return 0;}
 #ifdef LWPACK_OWNED_BOARD3
 s->decoded=prepared; /* begin has no subsequent failure return; ownership transfers */
#endif
 s->program.special_laser_probe=laser_probe;s->program.special_laser_context=s;
 s->program.lastspell_query=lastspell_query;s->program.lastspell_context=s;s->program.pre_callbacks=pre_callbacks;s->program.pre_callbacks_context=s;s->program.player=(rb_vec){192,384};s->program.capture_state=1;
 /* Persistent ledger/account values stay in place. Stage-only fields/pools reset.
    This deliberately preserves the core's synchronous full-power-clear callback. */
 memset(g->items.item,0,sizeof g->items.item);memset(g->items.item_cold,0,sizeof g->items.item_cold);ri_index_enable(&g->items);g->items.head=g->items.tail=-1;g->items.next_index=g->items.count=0;g->items.booked_orbs=g->items.total_orbs=g->items.pending_orbs=0;g->items.stage_point_items=0;g->items.gauge_delta=0;ri_set_gauge_suppression(&g->items,0);g->items.reward_active=g->items.reward_timer=0;g->items.spell_bonus_progress=0;g->items.drop_counter=rbt_rng_u16(&g->source_rng)%3;g->items.drop_schedule_index=rbt_rng_u16(&g->source_rng)%8;
 g->gauge.graze_stage=0;g->gauge.bomb=0;g->gauge.ramp=g->gauge.delay=0;g->gauge_ramp_fraction=g->gauge_delay_fraction=0;rca_cancel_init(&g->cancels);ri_spell_clock_init(&g->spell_clock);
 rbt2_clear_all_slots(&g->bullets);memset(g->shots,0,sizeof g->shots);memset(g->road.actors,0,sizeof g->road.actors);rr_index_enable(&g->road);memset(&g->schedule,0,sizeof g->schedule);memset(&g->exit,0,sizeof g->exit);
 g->endboss.stage_time_stop=0;g->endboss.boss.active=0;g->endboss.boss.spell_id=-1;g->midboss.boss.active=0;g->boss_kind=0;g->boss_id=0;g->lastword_stage=s;rb_index_enable(&s->bullets.base);rl_index_enable(&s->program.lasers);g->stage=9;g->frame_scale=1;campaign_core_stage_rank_reset(g);g->source_stage_index=s->program.current_stage;g->status=0;g->stage_cleared=0;g->ending_started=0;g->dialogue_started=g->dialogue_finished=0;g->previous_advance=g->advance_pressed=0;g->special_bomb=g->special_bomb_timer=g->item_time_orb_mode=g->deathbomb_freeze=g->source_death_pending=0;g->special_bomb_fraction=0;g->bullet_suppression=0;g->player_state=1;campaign_core_player_timer_set(g,ordinary?10:0);g->death_timer=1;g->death_window=18;g->x=192;g->y=384;g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;g->focus=g->youkai=g->focus_frames=0;ot_init(&g->option);g->option_x=192;g->option_y=288;g->homing_x=g->homing_y=-999;g->homing_boss_valid=0;g->power=g->items.power;g->lives=g->items.lives;s->last_misses=g->misses;s->attempts=1;
 rwbt_cache_programs(&s->bullets);return 1;
}
int campaign_lastword_begin(Game*g,size_t budget,int id,int showcase){
#ifdef LWPACK_OWNED_BOARD3
 if(!g||g->status==3||!g->bombs||g->tick||g->lastword_stage||budget<campaign_lastword_memory_bytes()||g->items.error)return 0;
 if(!rwp_challenge(id)||id<205)return 0;
 if(!showcase&&g->free_access&&cp_lastword_reason(&g->challenge_records,id)!=0)showcase=1;
 if(!showcase&&cp_lastword_reason(&g->challenge_records,id)!=0)return 0;
 lwpack_owner*prepared=NULL;if(!lwpack_owner_prepare(id,&prepared))return 0;
 int ok=campaign_practice_begin_impl(g,budget,id,showcase,0,prepared);if(!ok)lwpack_owner_release(prepared);return ok;
#else
 return campaign_practice_begin_impl(g,budget,id,showcase,0);
#endif
}
/* Only called after UI selection. g->source_rng already owns the live session
 * stream; ordinary launch/retry never replaces it with a fixed seed. */
int campaign_spell_practice_begin(Game*g,size_t budget,int id){return campaign_practice_begin_impl(g,budget,id,0,1
#ifdef LWPACK_OWNED_BOARD3
 ,NULL
#endif
 );}
void campaign_lastword_destroy(Game*g){if(g){
 if(g->lastword_stage)rwbt_uncache_programs(&g->lastword_stage->bullets);
 if(g->lastword_stage)rl_index_forget(&g->lastword_stage->program.lasers);
#ifdef LWPACK_OWNED_BOARD3
 CampaignLastword*s=g->lastword_stage;lwpack_owner*decoded=s?s->decoded:NULL;g->lastword_stage=NULL;
 free(s); /* all VM/timeline/pending/secondary borrower storage dies first */
 lwpack_owner_release(decoded);
#else
 if(g->lastword_stage)rb_index_forget(&g->lastword_stage->bullets.base);free(g->lastword_stage);g->lastword_stage=NULL;
#endif
}}
/* Keep this call separate so LTO specializes the same implementation for 1x.
 * Fractional clocks and all validation/error ordering stay in that implementation. */
static __attribute__((noinline,optimize("O3"))) rb_status unscaled_bullets(BulletContacts*c,int freeze)
{return rwbt_step_visit(&c->stage->bullets,1.f,freeze,bullet_visit,c);}
void campaign_lastword_step(Game*g,Input in){if(g)campaign_feedback_begin(g);if(!g||g->status)return;if(g->stage!=9||!g->lastword_stage){g->status=3;return;}CampaignLastword*s=g->lastword_stage;if(s->error){g->status=3;return;}
 /* Priority3 effects observe pre-Enemy dt. EX18 updates subsequent phases live. */
 campaign_core_bomb_shake(g,s->visual.screen_effect_counter);
 if(!screen_step(s))return;
 s->previous_fire=in.fire!=0;s->visual.laser_probe_count=s->visual.presentation_count=s->visual.effect_count=0;s->visual.background_tint=0;
 if(!s->program.scripted_freeze){
 if(!rca_cancel_tick(&g->cancels)){fail(s);return;}campaign_core_bomb_player(g,&in,0);campaign_core_life(g);if(g->status)return;
 if(g->misses!=s->last_misses){campaign_lastword_invalidate_capture(g);s->last_misses=g->misses;}
 if(g->player_state!=1&&g->player_state!=2){ot_focus(&g->option,in.focus);g->focus=g->option.focus;g->focus_frames=g->option.focus_frames;g->youkai=g->option.youkai;}
 in.dx=(in.dx>0)-(in.dx<0);in.dy=(in.dy>0)-(in.dy<0);
 if(g->player_state!=1&&g->player_state!=2&&!g->special_bomb){float speed=(g->focus?2:4)*g->frame_scale;if(in.dx&&in.dy)speed*=.7071067811865475f;g->x=fmaxf(8,fminf(376,g->x+in.dx*speed));g->y=fmaxf(16,fminf(432,g->y+in.dy*speed));}
 OtEnemy target=campaign_lastword_target(g,g->option.target);if(g->player_state!=1&&g->player_state!=2)ot_update_dt(&g->option,(OtVec){g->x,g->y},g->shot_timer,in.fire,&target,g->frame_scale);g->option_x=g->option.position.x;g->option_y=g->option.position.y;g->option_vx=g->option.velocity.x;g->option_vy=g->option.velocity.y;
 if(in.fire&&!0&&g->player_state!=1&&g->player_state!=2&&!g->special_bomb&&g->shot_timer<0){g->shot_timer=0;g->shot_timer_fraction=0;g->shot_timer_previous=-999;}
 if(g->player_state!=1&&g->player_state!=2&&!rst_gauge_tick(&g->gauge,&g->gauge_ramp_fraction,&g->gauge_delay_fraction,0,g->focus_frames,g->shot_timer,g->focus,g->frame_scale)){fail(s);return;}
 g->power=g->items.power;Input shoot=in;if(0)shoot.fire=0;campaign_core_shots(g,shoot);if(g->status)return;
 }
 s->program.captured_spellcards=(int)g->items.run_captures;s->program.spell_timer_frames=g->spell_clock.time_remaining;s->program.frame_scale=g->frame_scale;s->program.player=(rb_vec){g->x,g->y};s->program.player_youkaimode=g->youkai;s->program.bomb_active=campaign_core_bomb_active(g);s->program.player_state=g->player_state;s->program.lastspell_gate=0;g->lastspell_state=s->program.lastspell_gate;
 if(!g->deathbomb_freeze){campaign_core_enemy_begin(g,0);if(g->status)return;s->program.rank=g->road.rank;if(!rwh_timelines(&s->timeline)){fail(s);return;}g->homing_x=g->homing_y=-999;g->homing_boss_valid=0;for(unsigned i=0;i<RWP_ACTORS;i++){g->scan_slot=i;if(!rwp_tick_slot(&s->program,i,damage,s)){fail(s);return;}}campaign_core_enemy_end(g);}
 g->frame_scale=s->program.frame_scale;g->schedule.boss_present=s->program.boss_present;
 float bx=0,by=0;for(unsigned i=0;i<RWP_ACTORS;i++)if(s->program.actors[i].active&&s->program.actors[i].boss_slot>=0){bx=s->program.actors[i].motion.world.x;by=s->program.actors[i].motion.world.y;break;}
 g->spell_clock.capture_valid=s->program.capture_state>0;RiPlayer p=player(s);ri_spell_clock_update_dt(&g->spell_clock,&g->items,&p,bx,by,0,g->deathbomb_freeze,s->program.scripted_freeze,g->frame_scale);campaign_core_bomb_effects(g);ri_spell_effect_update_dt(&g->spell_clock,g->deathbomb_freeze||s->program.scripted_freeze,1,g->frame_scale);
 if(!g->deathbomb_freeze){ri_step_dt(&g->items,&p,g->frame_scale);rca_gauge_add(&g->gauge,g->items.gauge_delta,0);g->power=g->items.power;g->lives=g->items.lives;g->items.completeness|=RI_C_GAUGE|RI_C_DAMAGE|RI_C_GRAZE|RI_C_KILL|RI_C_FAMILIAR|RI_C_CANCEL|RI_C_DEATH|RI_C_SPELL;s->bullets.player=(rb_vec){g->x,g->y};s->bullets.player_valid=1;
   float scale=g->frame_scale;
    BulletContacts contacts=bullet_contacts(s);
    rb_status bullet_status=scale==1.f?unscaled_bullets(&contacts,s->program.scripted_freeze):
     rwbt_step_visit(&s->bullets,scale,s->program.scripted_freeze,bullet_visit,&contacts);
   if(bullet_status!=RB_OK){fail(s);return;}if(!rwl_tick(&s->program.lasers,&s->program.laser_clock,g->frame_scale,laser_probe,s)){fail(s);return;}if(g->bullet_suppression>0)--g->bullet_suppression;
 }
 if(s->timeline.retry_requested){s->visual.retry_menu=1;s->visual.next_supervisor=5;g->status=5;}
 if(g->items.error||s->program.error||s->timeline.error||0){fail(s);return;}s->local_tick++;g->tick++;
}
int campaign_lastword_host_wired(void){return 1;}

rb_pool *campaign_lastword_pool(const Game*g){return g&&g->lastword_stage?&g->lastword_stage->bullets.base:NULL;}
const rwbt_pool *campaign_lastword_bullet_pool(const Game*g){return g&&g->lastword_stage?&g->lastword_stage->bullets:NULL;}
rb_status campaign_lastword_emit(Game*g,const rb_descriptor*d,const rbt_program*p,rb_vec origin){
 if(!g||!g->lastword_stage)return RB_BAD_INPUT;
 rwbt_pool *pool=&g->lastword_stage->bullets;uint32_t old[RB_CAPACITY/32];rb_index_capture(&pool->base,old);
 rb_status result=rwbt_emit(pool,d,p,origin,(rb_vec){g->x,g->y},g->frame_scale);
 for(unsigned i=rb_index_new_next(&pool->base,old,0,RB_CAPACITY);i<RB_CAPACITY;i=rb_index_new_next(&pool->base,old,i+1,RB_CAPACITY)){g->bullet_grazed[i]=0;g->spawn_cancel_latched[i]=0;g->bullet_despawn_calls[i]=0;g->bullet_identity[i]=pool->extra[i].sprite_generation;if(g->bullet_suppression&&!(pool->base.bullets[i].flags&4096))pool->base.bullets[i].state=5;}
 return result;
}
static void laser_item(void*v,rl_vec pos){CampaignLastword*s=v;item(s,RI_POINT_STAR,s->laser_item_state,pos.x,pos.y);}
unsigned campaign_lastword_clear(Game*g,int mode,int despawn){
 if(!g||!g->lastword_stage)return 0;CampaignLastword*s=g->lastword_stage;unsigned count=0;int value=2000;
 for(unsigned k=0;k<RB_CAPACITY;k++){rb_bullet*b=&s->bullets.base.bullets[k];if(!b->state||(!despawn&&b->state==5))continue;
  int matched=rca_clear_cancel_managed(&g->cancels,(RcaVec){b->position.x,b->position.y},despawn?1:2,&g->shared_cancel_type);
  if(matched<0){fail(s);return count;}
  if(matched)item(s,g->shared_cancel_type,RI_AUTOCOLLECT,b->position.x,b->position.y);
  else if(despawn||mode!=4)item(s,RI_POINT_STAR,despawn?RI_AUTOCOLLECT:mode,b->position.x,b->position.y);
  if(despawn){g->items.score+=value;if(value<8000)value+=20;b->state=5;}
  else if(matched||mode!=4)rwbt_clear_slot(&s->bullets,k);else b->state=5;++count;
 }
 s->laser_item_state=despawn?RI_AUTOCOLLECT:mode;
 if(despawn)rl_despawn(&s->program.lasers,1,laser_item,s);else rl_clear(&s->program.lasers,mode,1,laser_item,s);
 g->bullet_suppression=10;s->bullets.suppression_frames=10;return count;
}
/* rwbt_step_visit validates all bullet floats before committing and invoking
 * this native visitor. Successful slot metrics come from the positive numeric
 * sprite table. Keep the general collision API's validation unchanged. */
static inline int outside_all_contacts(const BulletContacts*c,const rb_bullet*b,const rwbt_metrics*m){
 if(!c->empty)return 0;
 float bx=m->collision_x/2.0f+20.0f,by=m->collision_y/2.0f+20.0f;
 return c->left>b->position.x+bx||c->top>b->position.y+by||
  c->right<b->position.x-bx||c->bottom<b->position.y-by;
}
static __attribute__((always_inline)) inline int bullet_visit(void*v,rwbt_pool*pool,unsigned i){(void)pool;BulletContacts*c=v;CampaignLastword*s=c->stage;Game*g=s->game;rb_bullet*b=&s->bullets.base.bullets[i];if(!b->state||!s->bullets.extra[i].active_this_frame)return 1;
 rwbt_metrics metrics;if(!rwbt_slot_metrics(&s->bullets,i,&metrics))return fail(s);
 int inside=!(metrics.width/2.0f+b->position.x<0.0f||b->position.x-metrics.width/2.0f>384.0f||metrics.height/2.0f+b->position.y<0.0f||b->position.y-metrics.height/2.0f>448.0f);
 int cull=rwbt_should_cull(&s->bullets,i,inside);if(cull<0)return fail(s);if(cull){rwbt_release(&s->bullets,i);return 1;}
  unsigned serial=b->age,prior_state=b->state;if(prior_state!=1)b->state=1;unsigned age=s->bullets.extra[i].collision_age<0?0u:(unsigned)s->bullets.extra[i].collision_age;int saved_player_state=g->player_state;if((lastword_fixture_immunity||g->stress_immunity)&&g->player_state==0)g->player_state=3;int result=0;
 if(rwp_bullet_collision_allowed(&s->program,i)){
   if(outside_all_contacts(c,b,&metrics)){
   unsigned generation=s->bullets.extra[i].sprite_generation;
   if(g->bullet_identity[i]!=generation){g->bullet_identity[i]=generation;g->bullet_despawn_calls[i]=0;}
   result=g->status?-1:0;
  }else result=campaign_core_collision_at_age(g,i,b,s->bullets.extra[i].sprite_generation,0,metrics.collision_x,metrics.collision_y,age);
 }if(lastword_fixture_immunity||g->stress_immunity)g->player_state=saved_player_state;if(prior_state==5)b->state=5;if(b->age!=serial)b->age=serial;
 if(result<0)return fail(s);if(result)rwbt_release(&s->bullets,i);return 1;
}
static void laser_probe(void*v,const rl_rect*rect){CampaignLastword*s=v;Game*g=s->game;
 if(s->visual.laser_probe_count>=RL_CAPACITY*3){fail(s);return;}s->visual.laser_probes[s->visual.laser_probe_count++]=*rect;
 rl_player_state state=(lastword_fixture_immunity||g->stress_immunity)?RL_PLAYER_OTHER:g->player_state==0?RL_PLAYER_ALIVE:g->player_state==2?RL_PLAYER_DYING:g->player_state==1?RL_PLAYER_SPAWNING:RL_PLAYER_OTHER;
 rl_player p={{g->x,g->y},{.825f,.825f},state};rl_contact hit=rl_collide(rect,&p);
 if(hit.hit){s->visual.laser_hits++;campaign_core_miss(g);}
 if(hit.graze){campaign_core_rank_event(g,6);s->visual.laser_grazes++;RcaGrazeReward reward=rca_award_graze(&g->gauge,g->youkai,s->program.boss_present,s->program.source_spell_id>=0,1);g->items.score+=reward.score;for(int q=0;q<reward.apex_requests;q++)item(s,RI_TIME_APEX,RI_AUTOCOLLECT,g->x,g->y);}
}

unsigned campaign_lastword_active_transforms(const Game*g){if(!g||!g->lastword_stage)return 0;unsigned n=0;for(unsigned i=0;i<RB_CAPACITY;i++)if(g->lastword_stage->bullets.base.bullets[i].state&&g->lastword_stage->bullets.transforms[i].active)n++;return n;}

int campaign_lastword_geometry(const Game*g,unsigned slot,CampaignLastwordGeometry*out){if(!g||!g->lastword_stage||slot>=RWP_ACTORS||!out)return 0;const ActorHost*m=&g->lastword_stage->actor[slot];*out=(CampaignLastwordGeometry){m->sprite_script,m->sprite_bank,m->sprite_width,m->sprite_height};return 1;}

int campaign_lastword_bullet_visual(const Game*g,unsigned slot,CampaignLastwordBulletVisual*out){if(!g||!g->lastword_stage||!out||slot>=RB_CAPACITY)return 0;const rwbt_pool*p=&g->lastword_stage->bullets;rwbt_metrics m;if(!p->base.bullets[slot].state||!rwbt_slot_metrics(p,slot,&m))return 0;const rwbt_extra*x=&p->extra[slot];*out=(CampaignLastwordBulletVisual){x->anm_type,x->additive,x->collision_disabled,x->sprite_offset,x->alpha,x->alpha_timer,m.width,m.height};return 1;}

/* Practice-only player path. No life/power/bomb stock mutation on a real hit. */
void campaign_lastword_miss(Game*g){
 if(!g||!g->lastword_stage||g->player_state!=0)return;CampaignLastword*s=g->lastword_stage;
 ++g->misses;campaign_lastword_invalidate_capture(g);if(!s->program.failure_pending&&!rwp_begin_failure(&s->program)){fail(s);return;}
 g->player_state=2;campaign_core_player_timer_set(g,0);g->source_death_pending=0;g->death_window=2;g->death_timer=1;g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;ri_cancel_autocollect(&g->items);
}
void campaign_lastword_life(Game*g){
 if(!g||!g->lastword_stage)return;CampaignLastword*s=g->lastword_stage;
 if(g->special_bomb){
  if(g->special_bomb_timer>=40){g->special_bomb=0;g->gauge.bomb=0;campaign_lastword_force_dissolve(g,1);}
  else if(!rwc_tick_parts(&g->special_bomb_timer,&g->special_bomb_fraction,g->frame_scale)){fail(s);return;}
 }else if(g->player_state==2&&g->death_window==1){
  g->special_bomb=1;campaign_core_rank_event(g,-200);g->special_bomb_timer=1;g->special_bomb_fraction=0;g->item_time_orb_mode=1;g->gauge.bomb=1;g->player_state=3;campaign_core_player_timer_set(g,200);g->source_death_pending=0;for(unsigned i=0;i<RWP_ACTORS;i++)if(s->program.actors[i].active&&s->program.actors[i].boss_linked)s->program.actors[i].accepts_damage=0;ri_autocollect(&g->items);
 }
 if(g->player_state==2&&g->death_window>1){ri_death_window_tick(&g->items);--g->death_window;}
 if(g->player_state==1){g->death_window=0;g->player_cancel_cooldown=60;if(g->player_timer>=30){g->player_state=3;g->death_window=18;/* Practice retains the current30-frame spawning timer. */}}
 g->player_timer_previous=g->player_timer;
 if(g->player_state==3){if(!rwc_dec_parts(&g->player_timer,&g->player_timer_fraction,1,g->frame_scale)){fail(s);return;}if(g->player_timer<=0){g->player_state=0;campaign_core_player_timer_set(g,0);}}
 else if(!rwc_tick_parts(&g->player_timer,&g->player_timer_fraction,g->frame_scale)){fail(s);return;}
 if(g->player_cancel_cooldown>0){--g->player_cancel_cooldown;int k=rca_cancel_circle(&g->cancels,(RcaVec){g->x,g->y},0,0,0,-1);if(k<0)fail(s);else g->cancels.region[k].size=(RcaVec){768,896};}
 g->invuln=g->player_state==3?g->player_timer:0;g->death_timer=g->player_state==1||g->player_state==2?1:0;g->lives=g->items.lives;
}
int campaign_lastword_retry(Game*g,size_t budget){
 if(!g||!g->lastword_stage||!g->lastword_stage->timeline.retry_requested||budget<campaign_lastword_memory_bytes())return 0;
 int id=g->lastword_stage->program.current_spell,showcase=g->lastword_stage->showcase;rbt_rng ordinary_rng=g->source_rng;unsigned attempts=g->lastword_stage->attempts,captures=g->lastword_stage->captures;
 #ifdef LWPACK_OWNED_BOARD3
 lwpack_owner*prepared=NULL;
 /* New decode allocation/validation fails before saved snapshot or any destroy.
    The unchanged game_step caller may still report UI_ERROR on return0. */
 if(id>=205&&!lwpack_owner_prepare(id,&prepared))return 0;
#endif
 cp_records *saved=malloc(sizeof*saved);if(!saved){
#ifdef LWPACK_OWNED_BOARD3
 lwpack_owner_release(prepared);
#endif
 g->status=3;return 0;}
 *saved=g->challenge_records;unsigned access=g->free_access;game_destroy(g);game_init(g);g->free_access=access;g->challenge_records=*saved;free(saved);
 /* Fail closed before begin can overwrite an initialization error. The old
    attempt is not transactionally restored; the caller may dispose this Game. */
 /* Preserve the ordinary session stream even if reconstruction fails.
    This restores RNG only, not the destroyed attempt or its VM state. */
 if(id<205)g->source_rng=ordinary_rng;
 if(g->status==3||!g->bombs){
#ifdef LWPACK_OWNED_BOARD3
 lwpack_owner_release(prepared);
#endif
 g->status=3;return 0;}
#ifdef LWPACK_OWNED_BOARD3
 int ok=id<205?campaign_spell_practice_begin(g,budget,id):campaign_practice_begin_impl(g,budget,id,showcase,0,prepared);
 if(!ok){lwpack_owner_release(prepared);g->status=3;return 0;}
#else
 if(!(id<205?campaign_spell_practice_begin(g,budget,id):campaign_lastword_begin(g,budget,id,showcase))){g->status=3;return 0;}
#endif
 g->lastword_stage->attempts=attempts+1;g->lastword_stage->captures=captures;return 1;
}
void campaign_lastword_history(const Game*g,unsigned*attempts,unsigned*captures,int*showcase){if(attempts)*attempts=g&&g->lastword_stage?g->lastword_stage->attempts:0;if(captures)*captures=g&&g->lastword_stage?g->lastword_stage->captures:0;if(showcase)*showcase=g&&g->lastword_stage?g->lastword_stage->showcase:0;}

int campaign_lastword_trail(const Game*g,unsigned slot,CampaignLastwordTrail*out){if(!g||!g->lastword_stage||slot>=RWP_ACTORS||!out)return 0;const rwp_actor*a=&g->lastword_stage->program.actors[slot];if(!a->active||!a->trail_flags||a->trail_history<1||a->trail_history>96)return 0;*out=(CampaignLastwordTrail){a->trail_flags,a->trail_history,a->trail_stride,g->lastword_stage->actor[slot].trail};return 1;}

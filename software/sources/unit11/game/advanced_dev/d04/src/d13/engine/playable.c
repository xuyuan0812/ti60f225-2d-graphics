#include "playable.h"
#include "presentation_pacing.h"
#include "homing.h"
#include "campaign_visual_dump.h"
#include "../d07/campaign_bombs.h"
#include "../d26/shared_time.h"
#include "../d26/shared_gauge.h"
#include "campaign_stage2.h"
#include "campaign_stage3.h"
#include "campaign_stage4b.h"
#include "campaign_stage5.h"
#include "campaign_final.h"
#include "campaign_extra.h"
#include "campaign_lastword.h"
#include "bullet_driver.h"
#include "../d09/bullet_activation.h"
#include <math.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <inttypes.h>
extern const rr_profile normal_profiles[14];
#include "schedule.inc"
#include "fire_facts.inc"
/* Foreground component timings, independent of frame/scanout counters. */
volatile uint64_t game_perf_ticks[8];
volatile unsigned game_perf_calls;
#ifdef __riscv
extern uint64_t demo9_ticks(void);
#define GP_BEGIN uint64_t profile_stamp=demo9_ticks();++game_perf_calls
#define GP_TICK(i) do{uint64_t n_=demo9_ticks();game_perf_ticks[i]+=n_-profile_stamp;profile_stamp=n_;}while(0)
#else
#define GP_BEGIN ((void)0)
#define GP_TICK(i) ((void)0)
#endif
#include "main_stage_entry.inc"
static float clampf(float x,float a,float b){return fmaxf(a,fminf(b,x));}
static int rng(void *v,float *f){Game*g=v;*f=rbt_rng_unit(&g->source_rng);return 1;}
static int signed_rng(void*v,float*f){rng(v,f);*f=*f*2-1;return 1;}
static int random_angle(void*v,float*f){*f=rbt_rng_angle(&((Game*)v)->source_rng);return 1;}
static int random_u16(void*v,unsigned*out){*out=rbt_rng_u16(&((Game*)v)->source_rng);return 1;}
static int random_bounded(void*v,unsigned n,unsigned*out){if(!n)return 0;*out=rbt_rng_bounded(&((Game*)v)->source_rng,n);return 1;}
static int aim(void*v,rm_vec a,rm_vec p,float*f){(void)v;*f=a.x==p.x&&a.y==p.y?1.57079637f:atan2f(p.y-a.y,p.x-a.x);return 1;}
/* Actual AI sprite bounding geometry, not original ANM bounds. */
static int bounds(void*v,const rr_actor*a){(void)v;float r=16;return a->motion.world.x+r>=0&&a->motion.world.x-r<=384&&a->motion.world.y+r>=0&&a->motion.world.y-r<=448;}
static void spawn_item(Game*,int,int,float,float);
static int spawn_done(void*v,unsigned slot,const rb_bullet*b){Game*g=v;int done=ra_spawn_done(v,slot,b);if(done<0)return done;
 RcaCollision c=rca_spawn_cancel_managed((RcaVec){b->position.x,b->position.y},(b->flags&4096)!=0,&g->spawn_cancel_latched[slot],&g->shared_cancel_type,done,&g->cancels);
 if(!c.valid)return -1;for(int q=0;q<c.cancel_count;q++)spawn_item(g,c.cancel_type,RI_AUTOCOLLECT,b->position.x,b->position.y);
 return done;
}
static rb_status emit_source(Game*g,const rb_descriptor*d,const rbt_program*t,rb_vec o,rb_vec p,float mul){uint32_t old[RB_CAPACITY/32];campaign_bullet_index_capture(&g->bullets.base,old);rb_status r=rbt2_emit(&g->bullets,d,t,o,p,mul);for(unsigned k=campaign_bullet_index_next(&g->bullets.base,0);k<RB_CAPACITY;k=campaign_bullet_index_next(&g->bullets.base,k+1))if(!(old[k>>5]&(UINT32_C(1)<<(k&31)))){g->bullet_grazed[k]=0;g->spawn_cancel_latched[k]=0;g->bullet_despawn_calls[k]=0;g->bullet_identity[k]=g->bullets.extra[k].sprite_generation;if(g->bullet_suppression&&!(g->bullets.base.bullets[k].flags&4096))g->bullets.base.bullets[k].state=5;}return r;}
static void sound(void*v,int s,float x){(void)v;(void)s;(void)x;}
/* Original eligibility defaults are proven for the bounded road profiles.
   AI sprite loaded for each profile substitutes original ANM loadedSprite.
   Source predicates are explicit, never inferred from distance alone. */
static OtEnemy option_enemy(const rr_actor*a){OtEnemy e={0};if(!a)return e;e.id=a->id;e.active=a->active;e.attached=a->parent!=0;e.position=(OtVec){a->motion.position.x,a->motion.position.y};e.world=(OtVec){a->motion.world.x,a->motion.world.y};e.eligibility_known=(a->profile<=5||a->profile==10||a->profile==11||a->profile==12||a->profile==13||a->profile==15||a->profile==19||a->profile==20||a->profile==25||a->profile==32||a->profile==36||a->profile==43||a->profile==46);e.accepts_damage=1;return e;}
static int active_spell(const Game*g){return g->lastword_stage?campaign_lastword_spell_active(g):g->stage==8?campaign_extra_spell_active(g):g->stage>=6?campaign_final_spell_active(g):g->stage==5?campaign_stage5_spell_active(g):g->stage==4?campaign_stage4b_spell_active(g):g->stage==3?campaign_stage3_spell_active(g):g->stage==2?campaign_stage2_spell_active(g):(g->boss_kind==2&&g->endboss.boss.spell_id>=0);}
static int active_time_stop(const Game*g){return g->lastword_stage?campaign_lastword_time_stop(g):g->stage==8?campaign_extra_time_stop(g):g->stage>=6?campaign_final_time_stop(g):g->stage==5?campaign_stage5_time_stop(g):g->stage==4?campaign_stage4b_time_stop(g):g->stage==3?campaign_stage3_time_stop(g):g->stage==2?campaign_stage2_time_stop(g):g->endboss.stage_time_stop;}
static int active_boss_present(const Game*g){return g->lastword_stage?campaign_lastword_boss_present(g):g->stage==8?campaign_extra_boss_present(g):g->stage>=6?campaign_final_boss_present(g):g->stage==5?campaign_stage5_boss_present(g):g->stage==4?campaign_stage4b_boss_present(g):g->stage==3?campaign_stage3_boss_present(g):g->stage==2?campaign_stage2_boss_present(g):g->schedule.boss_present;}
static void invalidate_capture(Game*g){g->spell_clock.capture_valid=0;g->items.spell_bonus_progress=0;if(g->lastword_stage)campaign_lastword_invalidate_capture(g);else if(g->stage==8)campaign_extra_invalidate_capture(g);else if(g->stage>=6)campaign_final_invalidate_capture(g);else if(g->stage==5)campaign_stage5_invalidate_capture(g);else if(g->stage==4)campaign_stage4b_invalidate_capture(g);else if(g->stage==3)campaign_stage3_invalidate_capture(g);else if(g->stage==2)campaign_stage2_invalidate_capture(g);else rbc_invalidate_capture(g->boss_kind==2?&g->endboss.boss:&g->midboss.boss);}
void campaign_core_player_timer_set(Game*g,int value){g->player_timer=value;g->player_timer_fraction=0;g->player_timer_previous=-999;}
int campaign_core_damage_ticked(const Game*g){return g->player_timer_previous!=g->player_timer;}
int campaign_core_bomb_active(const Game*g){return campaign_bombs_active(g->bombs,g);}
int campaign_core_bomb_damage_enabled(const Game*g){return g->bombs&&g->bombs->bomb_damage_enabled;}
static void bomb_rank(Game*g,int amount){campaign_core_rank_event(g,-amount);}
void campaign_core_bomb_shake(Game*g,int counter){if(!g->bombs||campaign_bombs_shake(g->bombs,g,g->frame_scale,g->deathbomb_freeze,counter)<0)g->status=3;}
void campaign_core_bomb_player(Game*g,Input*in,int dialogue){if(g->lastword_stage){in->bomb=0;return;}CbFrame f={.bomb_key=in->bomb,.dialogue=dialogue,.last_spell=active_time_stop(g)!=0,.death_pending=g->source_death_pending,.window_max=18,.spell_active=active_spell(g),.dt=g->frame_scale,.invalidate_capture=invalidate_capture,.decrease_subrank=bomb_rank};BbOutput out={0};if(!g->bombs||campaign_bombs_player(g->bombs,g,&f,&out)<0){g->status=3;return;}if(out.accepted){campaign_core_player_timer_set(g,g->player_timer);g->source_death_pending=0;}if(campaign_core_bomb_active(g)&&!g->special_bomb)in->focus=out.focus;}
void campaign_core_bomb_effects(Game*g){g->feedback.effect_dt=g->deathbomb_freeze?0:g->frame_scale;if(!g->bombs||campaign_bombs_effects(g->bombs,g,g->frame_scale,g->deathbomb_freeze)<0)g->status=3;}
void campaign_core_bomb_spell_start(Game*g){campaign_bombs_spell_start(g->bombs);}
int campaign_core_bomb_damage(Game*g,float x,float y,float w,float h,int accepts,int*hit){if(!g->bombs){g->status=3;return 0;}int n=campaign_bombs_damage(g->bombs,g,x,y,w,h,accepts,hit,g->frame_scale);if(n<0){g->status=3;return 0;}return n;}
#include "feedback.inc"
void campaign_core_shot_contact(Game*g,unsigned i,float enemy_y){(void)enemy_y;feedback_contact(g,i);if(i>=128||!g->bombs||campaign_bombs_shot_contact(g->bombs,g,g->shot_x[i],g->shot_y[i],g->frame_scale)<0)g->status=3;}
size_t campaign_core_aux_memory_bytes(void){return campaign_bombs_bytes();}
void game_destroy(Game*g){campaign_dialogue_reset();rr_index_forget(&g->road);ri_index_forget(&g->items);campaign_bullet_index_forget(&g->bullets);campaign_lastword_destroy(g);campaign_extra_destroy(g);campaign_final_destroy(g);campaign_stage5_destroy(g);if(g->items.score>=10000000000LL)g->items.score=9999999990LL;campaign_stage4b_destroy(g);campaign_stage3_destroy(g);campaign_stage2_destroy(g);campaign_bombs_destroy(g->bombs);g->bombs=0;}
static RiPlayer item_player(const Game*g){return(RiPlayer){.x=g->x,.y=g->y,.focus=g->focus,.shot_timer=g->shot_timer,.dying=g->player_state==2,.spawning=g->player_state==1,.spell_active=active_spell(g),.extreme_human=rca_extreme_human(&g->gauge),.item_time_orb_mode=g->item_time_orb_mode,.shot_type=0,.graze=g->gauge.graze_stage};}
static void spawn_item(Game*g,int type,int state,float x,float y){RiPlayer p=item_player(g);ri_spawn(&g->items,type,state,x,y,&p);if(g->items.error)g->status=3;}
static void drop_items(Game*g,int type,int power,int points,float x,float y){RiPlayer p=item_player(g);if(!ri_drop_enemy(&g->items,type,power,points,0,x,y,&p))g->status=3;}
volatile uint32_t target_bench_hits_blocked;
static void player_miss(Game*g){
 /* Explicit user/demo/diagnostic immunity also covers Lastword contacts. */
 if(g->stress_immunity){if(g->player_state==0)++target_bench_hits_blocked;return;}
 if(g->lastword_stage){campaign_lastword_miss(g);return;}
 if(g->player_state!=0)return;
 if(active_time_stop(g)){++g->misses;g->player_state=2;campaign_core_player_timer_set(g,0);g->source_death_pending=0;g->death_window=2;g->death_timer=1;g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;ri_cancel_autocollect(&g->items);return;}
 ++g->misses;g->player_state=2;campaign_core_player_timer_set(g,0);g->source_death_pending=0;g->gauge.gauge=0;
 int n=g->items.bombs*6;if(g->items.booked_orbs>=ri_last_spell_threshold(g->source_stage_index,1))n+=7;if(n>15)n=15;
 if(active_spell(g)){n*=2;if(n>30)n=30;}
 g->deathbomb_freeze=g->items.bombs>0&&active_spell(g);g->death_window=g->items.bombs>0?n*9/5:2;g->death_timer=g->death_window;g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;ri_cancel_autocollect(&g->items);
}
static void update_player_life(Game*g){
 /* Source UpdateBombState precedes UpdateDeathAndRespawn. Forced dissolve
    after one drained frame never consumes a life, bomb or power. */
 if(g->special_bomb){
  if(g->special_bomb_timer>=120){g->special_bomb=0;g->gauge.bomb=0;if(g->stage==8)campaign_extra_force_dissolve(g,1);else if(g->stage>=6)campaign_final_force_dissolve(g,1);else if(g->stage==5)campaign_stage5_force_dissolve(g,1);else if(g->stage==4)campaign_stage4b_force_dissolve(g,1);else if(g->stage==3)campaign_stage3_force_dissolve(g,1);else if(g->stage==2)campaign_stage2_force_dissolve(g,1);else{g->endboss.stage_time_stop=0;g->endboss.pause_timer=0;g->endboss.boss.hp=0;g->endboss.main.hp=0;}}
  else if(!rst_tick(&g->special_bomb_timer,&g->special_bomb_fraction,g->frame_scale))g->status=3;
 }else if(active_time_stop(g)&&g->player_state==2&&g->death_window==1){
  g->special_bomb=1;campaign_core_rank_event(g,-200);g->special_bomb_timer=1;g->special_bomb_fraction=0;g->item_time_orb_mode=1;g->gauge.bomb=1;g->player_state=3;campaign_core_player_timer_set(g,200);g->source_death_pending=0;if(g->stage==8)campaign_extra_force_dissolve(g,0);else if(g->stage>=6)campaign_final_force_dissolve(g,0);else if(g->stage==5)campaign_stage5_force_dissolve(g,0);else if(g->stage==4)campaign_stage4b_force_dissolve(g,0);else if(g->stage==3)campaign_stage3_force_dissolve(g,0);else if(g->stage==2)campaign_stage2_force_dissolve(g,0);else g->endboss.main.accepts_damage=0;ri_autocollect(&g->items);invalidate_capture(g);
 }

 if(g->player_state==2){
  if(g->death_window){g->source_death_pending=1;ri_death_window_tick(&g->items);if(!--g->death_window){g->deathbomb_freeze=0;RiPlayer p=item_player(g);ri_death_commit(&g->items,g->x,g->y,&p);invalidate_capture(g);}}
  else if(g->player_timer>=30){
   if(g->items.lives<=0){g->status=2;return;}
   --g->items.lives;g->items.bombs=3;g->player_state=1;campaign_core_player_timer_set(g,0);g->source_death_pending=0;g->x=192;g->y=384;
  }
 }
 if(g->player_state==1){g->death_window=0;g->player_cancel_cooldown=60;if(g->player_timer>=30){g->player_state=3;g->death_window=18;campaign_core_player_timer_set(g,240);}}
 g->player_timer_previous=g->player_timer;if(g->player_state==3){if(!rst_decrement(&g->player_timer,&g->player_timer_fraction,g->frame_scale))g->status=3;if(g->player_timer<=0){g->player_state=0;campaign_core_player_timer_set(g,0);}}else if(!rst_tick(&g->player_timer,&g->player_timer_fraction,g->frame_scale))g->status=3;
 if(g->player_cancel_cooldown>0){--g->player_cancel_cooldown;
 int k=rca_cancel_circle(&g->cancels,(RcaVec){g->x,g->y},0,0,0,-1);if(k<0)g->status=3;else g->cancels.region[k].size=(RcaVec){768,896};}
 g->invuln=g->player_state==3?g->player_timer:0;g->death_timer=g->player_state==1||g->player_state==2?1:0;g->lives=g->items.lives;
}
static void death_rewards(Game*g,const rr_actor*a){
 unsigned j=(unsigned)(a-g->road.actors);
 rca_gauge_add(&g->gauge,g->focus?200:-200,0);
 RiPlayer dp=item_player(g);int bomb_hit=g->damage_bomb_tick[j]==g->tick?g->damage_bomb_hit[j]:campaign_core_bomb_active(g);if(!ri_drop_enemy(&g->items,g->item_drop[j],0,0,bomb_hit,a->motion.world.x,a->motion.world.y,&dp))g->status=3;
 if(rca_death_orbs(&g->gauge,a->pending!=0))spawn_item(g,RI_TIME,RI_AUTOCOLLECT,a->motion.world.x,a->motion.world.y);
}
static int chain_scatter(void*v,RcaVec c,float radius,int state){Game*g=v;
 /* Original static callsites 42affe/42b167: radius RNG BEFORE angle RNG. */
 float r=rbt_rng_unit(&g->source_rng)*radius,a=rbt_rng_angle(&g->source_rng);
 spawn_item(g,RI_TIME,state,c.x+cosf(a)*r,c.y+sinf(a)*r);return !g->status;
}
static int chain_direct(void*v,RcaVec p,int state){Game*g=v;spawn_item(g,RI_TIME,state,p.x,p.y);return !g->status;}
static void chain_rewards(Game*g,const rr_actor*parent){
 unsigned ids[RR_CAPACITY],n=0;
 for(unsigned j=0;j<RR_CAPACITY;j++)if(g->road.actors[j].active&&g->road.actors[j].parent==parent->id)ids[n++]=g->road.actors[j].id;
 for(unsigned i=1;i<n;i++){unsigned id=ids[i],j=i;while(j&&ids[j-1]>id){ids[j]=ids[j-1];--j;}ids[j]=id;}
 RcaChain chain={(int)n,0,campaign_core_bomb_active(g),parent->id==g->boss_id};
 for(unsigned i=0;i<n;i++){rr_actor*c=rr_find(&g->road,ids[i]);if(!c)continue;
  int inherit=1;for(unsigned fi=0;fi<REP_FAMILIARS;fi++)if(g->end_familiar_ids[fi]==c->id)inherit=g->endboss.familiars[fi].inherited_offset;
  if(inherit)c->motion.offset=parent->motion.position;
  c->motion.world=(rm_vec){c->motion.position.x+c->motion.offset.x,c->motion.position.y+c->motion.offset.y};
  if(!rca_chain_child(&chain,(RcaVec){c->motion.world.x,c->motion.world.y},&g->cancels,chain_scatter,g)){g->status=3;return;}
  if(!g->schedule.boss_present||(g->boss_kind==2&&g->endboss.boss.spell_id>=0))drop_items(g,RI_POINT_SMALL,0,0,c->motion.world.x,c->motion.world.y);
  g->item_drop[c-g->road.actors]=-2;
 }
 if(n)g->items.gauge_suppression_fraction=0;
 if(n&&!rca_chain_parent((int)n,(RcaVec){parent->motion.world.x,parent->motion.world.y},&g->cancels,chain_scatter,g,&g->items.gauge_suppression_timer))g->status=3;
 if(parent->parent){g->items.gauge_suppression_fraction=0;g->gauge_ramp_fraction=g->gauge_delay_fraction=0;if(!rca_chain_attached(&g->gauge,(RcaVec){parent->motion.world.x,parent->motion.world.y},chain_direct,g,&g->items.gauge_suppression_timer))g->status=3;g->item_drop[parent-g->road.actors]=-2;}
}
static int endboss_control_host(void*v,const rbc_event*e){Game*g=v;if(e->kind==RBC_DEATH||e->kind==RBC_LIFE_TRANSITION){rr_actor*a=rr_find(&g->road,g->boss_id);if(a){a->motion=g->endboss.main.motion;chain_rewards(g,a);}}
 if(e->kind==RBC_DEATH)rca_gauge_add(&g->gauge,g->focus?200:-200,0);
 int ok=!g->status&&rep_boss_host(&g->endboss,e);
 if(e->kind==RBC_DEATH&&rca_death_orbs(&g->gauge,0))spawn_item(g,RI_TIME,RI_AUTOCOLLECT,g->endboss.motion.world.x,g->endboss.motion.world.y);return ok&&!g->status;}
static int midboss_control_host(void*v,const rbc_event*e){Game*g=v;if(e->kind==RBC_DEATH){rr_actor*a=rr_find(&g->road,g->boss_id);if(a){a->motion=g->midboss.motion;chain_rewards(g,a);}}
 if(e->kind==RBC_DEATH)rca_gauge_add(&g->gauge,g->focus?200:-200,0);
 int ok=!g->status&&rmp_boss_host(&g->midboss,e);
 if(e->kind==RBC_DEATH&&rca_death_orbs(&g->gauge,0))spawn_item(g,RI_TIME,RI_AUTOCOLLECT,g->midboss.motion.world.x,g->midboss.motion.world.y);return ok&&!g->status;}
static void event(void*v,const rr_actor*a,int e,int why){Game*g=v;if(e==4&&why==RR_DEATH)chain_rewards(g,a);if(e==RR_EVENT_SPAWN){campaign_feedback_target(g,(unsigned)(a-g->road.actors),a->id,a->motion.world.x,a->motion.world.y,0,0);unsigned j=(unsigned)(a-g->road.actors);g->actor_id[j]=a->id;g->last_age[j]=0;g->phase_death[j]=0;g->item_drop[j]=-2;g->hit_accumulator[j]=40;g->shield[j]=(a->profile==1||a->profile==3||a->profile==5||a->profile==11)?30:0;}if(e==RR_EVENT_REMOVE){if(why==RR_PARENT_DEATH||why==RR_PARENT_RETREAT)rca_gauge_add(&g->gauge,g->focus?200:-200,0);for(unsigned k=0;k<8;k++)if(g->familiar_ids[k]==a->id)g->familiar_ids[k]=0;ot_remove(&g->option,a->id);if(why==RR_DEATH){if(a->id!=g->boss_id)campaign_feedback_death(g,(unsigned)(a-g->road.actors),a->id,a->motion.world.x,a->motion.world.y,0,0,0,0);death_rewards(g,a);if(a->pending||g->phase_death[a-g->road.actors])g->script_clear_kills++;else g->kills++;g->last_kill_x=a->motion.world.x;g->last_kill_y=a->motion.world.y;g->last_kill_tick=g->tick;}if(why==RR_RETREAT||why==RR_SCRIPT_END)g->withdrawals++;}}
static int boss_event(void*,const rmp_event*);
static int endboss_event(void*,const rep_event*);
static void endboss_clear_bullets(Game*,unsigned);
static void endboss_mark_nonboss(Game*);
static rbc_state *current_boss(Game *g){return g->boss_kind==2?&g->endboss.boss:&g->midboss.boss;}
static rm_motion *current_motion(Game *g){return g->boss_kind==2?&g->endboss.motion:&g->midboss.motion;}
static void source_event(Game*g,unsigned kind,unsigned entity,unsigned count,float x,float y){if(g->source_event_count<512)g->source_events[g->source_event_count++]=(SourceEvent){g->tick,kind,entity,count,x,y};else g->status=3;}

static rr_actor *allocate_external(Game*g,unsigned sub,unsigned hp,unsigned parent){
 if(!hp||hp>65535||g->road.next_id==UINT32_MAX||g->road.spawned==UINT32_MAX){g->road.error=RR_BAD_INPUT;return 0;}
 for(unsigned j=0;j<RR_CAPACITY;j++)if(!g->road.actors[j].active){rr_actor*a=g->road.actors+j;memset(a,0,sizeof*a);a->id=++g->road.next_id;a->profile=sub;a->hp=hp;a->active=1;rr_index_mark(&g->road,j);a->parent=parent;a->allow_offscreen=1;++g->road.spawned;event(g,a,RR_EVENT_SPAWN,0);return a;}++g->road.pool_dropped;return 0;
}
static int control(rs_state*s,const rs_event*e,void*v){
 Game*g=v;
 if(e->value==3){
  if(e->argument==1){
   if(!rbc_message1(&g->exit,&g->endboss.boss)){g->status=3;return -1;}
   g->ending_started=1;campaign_message_start(&g->ending);ri_autocollect(&g->items);
   endboss_clear_bullets(g,SE_DIALOGUE_CLEAR);endboss_mark_nonboss(g);return 1;
  }
  if(e->argument!=0){g->status=3;return -1;}
  g->dialogue_started=1;g->dialogue_skip_adapter=1;campaign_dialogue_begin(g,1);
  endboss_clear_bullets(g,SE_DIALOGUE_CLEAR);endboss_mark_nonboss(g);ri_autocollect(&g->items);return 1;
 }
 if(e->value==4)return g->dialogue_finished>=1;
 if(e->value==5)return g->dialogue_finished>=2;
 if(e->value==6)return rbc_pending_slot(&g->endboss.boss,g->boss_id,e->argument)?1:-1;
 if(e->value!=1)return -1;
 if(e->argument==14)return 1;
 if(e->argument==15||e->argument==25){
  unsigned sub=e->argument;
  rr_actor*a=allocate_external(g,sub,sub==15?6000:60000,0);
  if(!a)return g->road.error?-1:1;
  g->boss_kind=sub==15?1:2;g->boss_id=a->id;g->boss_spawn_tick=g->tick;
  g->boss_schedule_id=rs_create(s,&e->spawn);if(!g->boss_schedule_id)return -1;
  if(sub==15){g->midboss.player=(rb_vec){g->x,g->y};if(!rmp_spawn(&g->midboss,a->id))return -1;}
  else {g->endboss.player=(rb_vec){g->x,g->y};if(!rep_spawn(&g->endboss,a->id))return -1;}
  a->motion=*current_motion(g);return 1;
 }
 if(e->argument==37){
  g->lastspell_state=ri_last_spell_state(&g->items,0,1);
  if(g->lastspell_state<0){source_event(g,SE_LASTSPELL_UNKNOWN,g->boss_id,0,0,0);g->status=1;return 0;}
  if(!g->lastspell_state)return rep_spawn_lastspell(&g->endboss,g->boss_id,0)?1:-1;
  rr_actor*a=allocate_external(g,37,60000,0);if(!a)return -1;
  g->boss_id=a->id;g->boss_kind=2;g->boss_schedule_id=rs_create(s,&e->spawn);if(!g->boss_schedule_id)return -1;
  g->boss_drop_power=g->boss_drop_point=0;if(!rep_spawn_lastspell(&g->endboss,a->id,2))return -1;
  a->motion=g->endboss.motion;return 1;
 }
 if(e->argument>=14)return -1;
 if(s->boss_present||s->suppress_spawns)return 1;
 unsigned spawned=rr_spawn(&g->road,e->argument,(rm_vec){e->spawn.x/256.f,e->spawn.y/256.f},e->spawn.mirrored,e->spawn.hp);rr_actor*a=rr_find(&g->road,spawned);if(a)g->item_drop[a-g->road.actors]=e->spawn.item;
 return g->road.error?-1:1;
}
static unsigned source_bullet_clear(Game*g,int mode,int despawn){
 if(g->lastword_stage)return campaign_lastword_clear(g,mode,despawn);
 if(g->stage==8)return campaign_extra_clear(g,mode,despawn);
 if(g->stage>=6)return campaign_final_clear(g,mode,despawn);
 if(g->stage==5)return campaign_stage5_clear(g,mode,despawn);
 if(g->stage==4)return campaign_stage4b_clear(g,mode,despawn);
 if(g->stage==3)return campaign_stage3_clear(g,mode,despawn);
 unsigned count=0;int value=2000;
 for(unsigned k=0;k<RB_CAPACITY;k++){rb_bullet*b=g->bullets.base.bullets+k;
  if(!b->state||(!despawn&&b->state==5))continue;
  int matched=rca_clear_cancel_managed(&g->cancels,(RcaVec){b->position.x,b->position.y},despawn?1:2,&g->shared_cancel_type);
  if(matched<0){g->status=3;return count;}
  if(matched)spawn_item(g,g->shared_cancel_type,RI_AUTOCOLLECT,b->position.x,b->position.y);
  else if(despawn||mode!=4)spawn_item(g,RI_POINT_STAR,despawn?RI_AUTOCOLLECT:mode,b->position.x,b->position.y);
  if(despawn){g->items.score+=value;if(value<8000)value+=20;b->state=5;}
  else if(matched||mode!=4)rbt2_clear_slot(&g->bullets,k);
  else b->state=5;
  ++count;
 }
 g->bullet_suppression=10;return count;
}
static void clear_phase(Game*g,int timeout){
 unsigned before=g->cleared_bullets;
 g->cleared_bullets+=source_bullet_clear(g,timeout?4:1,!timeout);
 /* HandleTimerCallback sets each nonboss life to zero; resolve at its real slot.
    Death uses KillAllNonBossEnemies. Pending removals preserve scan ordering. */
 for(unsigned j=0;j<RR_CAPACITY;j++){rr_actor*a=g->road.actors+j;if(a->active&&a->id!=g->boss_id){a->hp=0;g->phase_death[j]=1;++g->phase_removed_enemies;}}
 source_event(g,timeout?SE_TIMEOUT_REMOVE_BULLETS_4:SE_DEATH_DESPAWN_BULLETS_8000,g->boss_id,g->cleared_bullets-before,g->midboss.motion.world.x,g->midboss.motion.world.y);
 source_event(g,SE_PHASE_NONBOSS_DEATH,g->boss_id,g->phase_removed_enemies,0,0);
 if(timeout&&g->player_state==0){g->player_state=3;campaign_core_player_timer_set(g,70);g->invuln=70;}
}
static int boss_event(void*v,const rmp_event*e){Game*g=v;
 if(e->kind==RMP_SHOT){rb_status r=emit_source(g,&e->shot,&e->transforms,e->origin,(rb_vec){g->x,g->y},1);return r==RB_OK||r==RB_POOL_CLIPPED;}
 if(e->kind==RMP_PRESENTATION){++g->presentation_events;return 1;} /* exact source presentation fact counted, no duration/physics guessed */
 if(e->kind==RMP_FAMILIAR_SPAWN){unsigned i=e->actor-1;if(i>=8)return 0;rr_actor*a=allocate_external(g,e->sub,(unsigned)e->args[0],g->boss_id);if(!a){if(g->road.error)return 0;g->midboss.familiars[i].active=0;g->familiar_ids[i]=0;return 1;}g->familiar_ids[i]=a->id;a->motion=g->midboss.familiars[i].motion;a->age=g->midboss.familiars[i].age;return 1;}
 if(e->kind==RMP_FAMILIAR_REMOVE){unsigned i=e->actor-1;if(i>=8)return 0;rr_actor*a=rr_find(&g->road,g->familiar_ids[i]);if(a){a->parent=0;a->motion.offset=g->midboss.motion.position;a->pending=1;a->pending_reason=RR_PARENT_RETREAT;}else g->familiar_ids[i]=0;return 1;}
 if(e->kind!=RMP_CONTROL)return 0;
 campaign_core_phase_outcome(g,&e->control);
 switch(e->control.kind){
 case RBC_REGISTER:return rs_register_boss(&g->schedule,0,g->boss_schedule_id);
 case RBC_UNREGISTER:if(!rs_unregister_boss(&g->schedule,0,g->boss_schedule_id))return 0;rs_remove(&g->schedule,g->boss_schedule_id,RS_SCRIPT_END);rr_remove(&g->road,g->boss_id,RR_SCRIPT_END);g->boss_end_tick=g->tick;++g->midboss_unregisters;source_event(g,SE_BOSS_UNREGISTER,g->boss_id,1,0,0);return 1;
 case RBC_DEATH:{rr_actor*a=rr_find(&g->road,g->boss_id);if(a)campaign_feedback_death(g,(unsigned)(a-g->road.actors),a->id,g->midboss.motion.world.x,g->midboss.motion.world.y,1,0,g->midboss.boss.death_mode,0);}++g->midboss_kills;drop_items(g,-2,3,5,g->midboss.motion.world.x,g->midboss.motion.world.y);clear_phase(g,0);break;
 case RBC_TIMEOUT:++g->midboss_timeouts;clear_phase(g,1);break;
 case RBC_END_SPELL:case RBC_ENTER:break;
 default:return 0;
 }return 1;
}
/* Endboss callbacks are distinct from the frozen midboss projection. */
static int item_clear_bullets(void*v){Game*g=v;g->cleared_bullets+=source_bullet_clear(g,1,0);return !g->status;}
static void endboss_clear_bullets(Game*g,unsigned kind){
 int despawn=kind==SE_SPELL_END||kind==SE_DEATH_DESPAWN_BULLETS_8000;
 unsigned n=source_bullet_clear(g,kind==SE_TIMEOUT_REMOVE_BULLETS_4?4:1,despawn);
 g->cleared_bullets+=n;source_event(g,kind,g->boss_id,n,g->endboss.motion.world.x,g->endboss.motion.world.y);
}

static void endboss_mark_nonboss(Game*g){
 unsigned n=0;
 for(unsigned j=0;j<RR_CAPACITY;j++){rr_actor*a=g->road.actors+j;if(a->active&&a->id!=g->boss_id){a->hp=0;g->phase_death[j]=1;++n;for(unsigned q=0;q<REP_FAMILIARS;q++)if(g->end_familiar_ids[q]==a->id)g->endboss.familiars[q].hp=0;}}
 g->phase_removed_enemies+=n;source_event(g,SE_PHASE_NONBOSS_DEATH,g->boss_id,n,0,0);
}
static void give_invulnerability(Game*g,int frames){if(g->player_state==0){g->player_state=3;campaign_core_player_timer_set(g,frames);g->invuln=frames;}}
static int endboss_event(void*v,const rep_event*e){
 Game*g=v;
 if(e->kind==REP_SHOT){rb_status r=emit_source(g,&e->shot,&e->transforms,e->origin,(rb_vec){g->x,g->y},1);return r==RB_OK||r==RB_POOL_CLIPPED;}
 if(e->kind==REP_PRESENTATION){if(e->opcode==184)g->items.spell_bonus_disabled=((int)e->args[0])&1;if(e->opcode==155)g->items.spell_bonus_limit=99999990u;++g->presentation_events;if(e->opcode==95)endboss_mark_nonboss(g);return 1;}
 if(e->kind==REP_FAMILIAR_SPAWN){
  unsigned i=e->actor-1;if(i>=REP_FAMILIARS)return 0;
  rep_familiar*f=&g->endboss.familiars[i];
  rr_actor*a=allocate_external(g,e->sub,(unsigned)e->hp,f->linked?g->boss_id:0);
  if(!a){if(g->road.error)return 0;f->active=0;g->end_familiar_ids[i]=0;return 1;}
  g->end_familiar_ids[i]=a->id;g->end_familiar_generations[i]=e->generation;
  a->motion=f->motion;a->age=f->age;g->shield[a-g->road.actors]=f->damage_reduction;return 1;
 }
 if(e->kind==REP_FAMILIAR_READY){
  unsigned i=e->actor-1;if(i>=REP_FAMILIARS||g->end_familiar_generations[i]!=e->generation)return 0;
  rep_familiar*f=&g->endboss.familiars[i];rr_actor*a=rr_find(&g->road,g->end_familiar_ids[i]);if(!a)return 0;
  a->motion=f->motion;a->age=f->age;a->hp=f->hp;a->parent=f->linked?g->boss_id:0;g->shield[a-g->road.actors]=f->damage_reduction;return 1;
 }
 if(e->kind==REP_FAMILIAR_REMOVE){
  unsigned i=e->actor-1;if(i>=REP_FAMILIARS||g->end_familiar_generations[i]!=e->generation)return 0;
  rr_actor*a=rr_find(&g->road,g->end_familiar_ids[i]);
  if(a)rr_remove(&g->road,a->id,e->reason==REP_REMOVE_SCRIPT?RR_SCRIPT_END:RR_PARENT_RETREAT);
  g->end_familiar_ids[i]=0;return 1;
 }
 if(e->kind!=REP_CONTROL)return 0;
 const rbc_event*b=&e->control;campaign_core_phase_outcome(g,b);
 switch(b->kind){
 case RBC_REGISTER:return rs_register_boss(&g->schedule,0,g->boss_schedule_id);
 case RBC_UNREGISTER:
  if(!rs_unregister_boss(&g->schedule,0,g->boss_schedule_id))return 0;
  rs_remove(&g->schedule,g->boss_schedule_id,RS_SCRIPT_END);
  ++g->endboss_unregisters;g->boss_end_tick=g->tick;
  source_event(g,SE_BOSS_UNREGISTER,g->boss_id,1,0,0);
  return 1; /* generic actor death is handled later in this same scan */
 case RBC_LIFE_TRANSITION:
  ++g->endboss_life_transitions;endboss_mark_nonboss(g);give_invulnerability(g,70);
  source_event(g,SE_LIFE_CALLBACK,g->boss_id,(unsigned)b->sub,0,0);break;
 case RBC_TIMEOUT:
  g->items.spell_bonus_progress=0;g->spell_clock.capture_valid=0;++g->endboss_timeouts;endboss_clear_bullets(g,SE_TIMEOUT_REMOVE_BULLETS_4);endboss_mark_nonboss(g);give_invulnerability(g,70);break;
 case RBC_DEATH:
  {rr_actor*a=rr_find(&g->road,g->boss_id);if(a)campaign_feedback_death(g,(unsigned)(a-g->road.actors),a->id,g->endboss.motion.world.x,g->endboss.motion.world.y,1,g->endboss.main.youkai_aligned,g->endboss.boss.death_mode,0);}
  ++g->endboss_kills;
  if(g->endboss.boss.death_mode==3){g->endboss.pause_timer=0;give_invulnerability(g,90);} /* deathMode3 skips DropItems */
  else {
   drop_items(g,-2,g->boss_drop_power,g->boss_drop_point,g->endboss.motion.world.x,g->endboss.motion.world.y);g->boss_drop_power=g->boss_drop_point=0;
   if(b->spell_id<0){endboss_clear_bullets(g,SE_DEATH_DESPAWN_BULLETS_8000);endboss_mark_nonboss(g);}
  }
  break;
 case RBC_START_SPELL:campaign_core_spell_history_begin(g,b->spell_id);campaign_core_bomb_spell_start(g);if(!ri_spell_clock_start_bonus(&g->spell_clock,&g->items,g->endboss.boss.timer_limit,g->endboss.main.motion.position.x,g->endboss.main.motion.position.y,(unsigned)e->args[2],0))return 0;endboss_clear_bullets(g,SE_SPELL_START);break;
 case RBC_END_SPELL:
  campaign_core_spell_history_end(g,g->endboss.boss.capture_valid&&!g->endboss.boss.timed_out);
  if(!ri_spell_clock_end(&g->spell_clock,&g->items,g->endboss.boss.capture_valid,g->endboss.boss.timed_out,0))return 0;
  if(b->spell_id>=0&&!g->endboss.boss.capture_valid)g->endboss.stage_time_stop=0;
  if(b->spell_id>=0){
   if(!g->endboss.boss.timed_out){endboss_clear_bullets(g,SE_SPELL_END);endboss_mark_nonboss(g);
    if(g->endboss.boss.capture_valid){g->reward_effect_timer=0;}}
   give_invulnerability(g,70);
  }break;
 case RBC_ENTER:ri_stage1_drop_counts((unsigned)b->sub,&g->boss_drop_power,&g->boss_drop_point);break;
 default:return 0;
 }
 return 1;
}
void campaign_core_rank_event(Game*g,int delta){if(!rrank_apply(&g->rank_state,delta)){g->status=3;return;}g->road.rank=g->midboss.rank=g->endboss.rank=g->rank_state.rank;}
static void rank_item_callback(void*v,int d){campaign_core_rank_event(v,d);}
void campaign_core_stage_rank_reset(Game*g){g->stage_result_credited=g->result_pending=0;g->result_bonus=0;if(!rrank_stage_reset(&g->rank_state)){g->status=3;return;}g->enemy_manager_timer=0;g->enemy_manager_previous=-999;g->enemy_manager_fraction=0;}
void campaign_core_enemy_begin(Game*g,int dialogue){feedback_maintenance(g);if(!rrank_periodic(&g->rank_state,g->enemy_manager_timer,g->enemy_manager_previous!=g->enemy_manager_timer,dialogue,g->items.lives)){g->status=3;return;}g->road.rank=g->midboss.rank=g->endboss.rank=g->rank_state.rank;}
void campaign_core_enemy_end(Game*g){g->enemy_manager_previous=g->enemy_manager_timer;if(!rst_tick(&g->enemy_manager_timer,&g->enemy_manager_fraction,g->frame_scale))g->status=3;}
void campaign_core_result_start(Game*g){if(g->result_pending||g->stage_result_credited){g->status=3;return;}g->result_pending=1;g->result_stage=g->source_stage_index;g->result_power=g->items.power;g->result_orbs=g->items.booked_orbs;g->result_points=g->items.stage_point_items;g->result_graze=g->gauge.graze_stage;}
void campaign_core_result_update(Game*g){if(!g->result_pending)return;static const int base[]={1000000,1500000,2000000,2500000,2500000,3000000,4000000,6000000,6660000};int stage=g->result_stage;if(stage<0||stage>8){g->status=3;return;}int64_t score=base[stage]+(int64_t)g->result_graze*50+(int64_t)g->result_points*5000+(int64_t)g->result_orbs*100;if(stage>=6)score+=(int64_t)g->items.lives*2500000+(int64_t)g->items.bombs*500000;if(stage==7)score+=(int64_t)2000000*(12-g->clock_time);switch(g->items.difficulty){case 0:score/=2;break;case 2:score=score*12/10;break;case 3:score=score*15/10;break;case 4:score*=2;break;}switch(g->initial_life_count){case 3:score=score*5/10;break;case 4:score=score*2/10;break;case 5:score/=10;break;case 6:score/=20;break;}g->result_bonus=score;g->items.score+=(score/10)*100;g->result_pending=0;g->stage_result_credited=1;}
void game_init(Game*g){memset(g,0,sizeof *g);cp_records_init(&g->challenge_records);assert(cp_run_begin(&g->challenge_records,&g->challenge_run,CP_SOURCE_RULES,CP_GAME,0,1,0));g->last_phase_kind=-1;g->frame_scale=1;g->bombs=campaign_bombs_create();if(!g->bombs){g->status=3;return;}assert(rrank_init(&g->rank_state,1));g->enemy_manager_previous=-999;g->rng=0x83a71f21;g->source_rng.seed=0x1f21;g->x=192;g->y=384;g->option_x=192;g->option_y=288;g->lives=3;g->stage=1;g->lastspell_state=-1;RiParams ip=ri_boundary_params();assert(ri_init(&g->items,&ip,1,0));ri_index_enable(&g->items);g->initial_life_count=3;g->items.lives=g->initial_life_count;g->items.bombs=3;g->items.drop_counter=rbt_rng_u16(&g->source_rng)%3;g->items.drop_schedule_index=rbt_rng_u16(&g->source_rng)%8;g->player_state=1;g->death_window=18;campaign_core_player_timer_set(g,120);g->items.random=rng;g->items.context=g;g->items.rank_delta=rank_item_callback;g->items.clear_bullets=item_clear_bullets;assert(rca_gauge_init(&g->gauge,0));g->shot_timer=-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;g->homing_x=g->homing_y=-999;ot_init(&g->option);assert(rr_init(&g->road,normal_profiles,14,10));rr_index_enable(&g->road);g->road.context=g;g->road.rng=signed_rng;g->road.aim=aim;g->road.bounds=bounds;g->road.event=event;g->road.player=(rm_vec){g->x,g->y};rbt2_init(&g->bullets);campaign_bullet_index_enable(&g->bullets);assert(rep_init(&g->endboss,1,10,endboss_event,random_angle,random_bounded,rng,random_u16,g));assert(rmp_init(&g->midboss,1,10,boss_event,random_angle,random_bounded,g));g->endboss.boss.host=endboss_control_host;g->endboss.boss.context=g;g->midboss.boss.host=midboss_control_host;g->midboss.boss.context=g;g->bullets.base.context=g;g->bullets.base.random=rng;g->bullets.base.spawn_done=spawn_done;g->bullets.base.sound=sound;campaign_bullet_set_noop_sound(sound);rb_set_readonly_spawn(spawn_done);assert(rs_init(&g->schedule,lane0,sizeof lane0/sizeof *lane0,lane1,sizeof lane1/sizeof *lane1,2));g->schedule.context=g;g->schedule.control=control;}
static void emit(Game*g,rr_actor*a,const FireFact*f){rb_vec o={a->motion.world.x,a->motion.world.y},p={g->x,g->y};float dx=p.x-o.x,dy=p.y-o.y;if(dx*dx+dy*dy<1024)return;rb_descriptor d=f->d;if(f->random_angle){d.angle=0;} /* diagnostic unresolved float operand10069 */rb_rank_influence r=rb_initial_rank();rb_apply_rank(&d,&r,g->road.rank,0);unsigned clipped=g->bullets.base.clipped;rb_status st=emit_source(g,&d,&(rbt_program){0},o,p,1);if(st==RB_POOL_CLIPPED&&g->bullets.base.clipped==clipped)++g->bullets.base.clipped;if(st!=RB_OK&&st!=RB_POOL_CLIPPED)g->status=3;}
static void enemy_fire(Game*g,rr_actor*a,unsigned age){unsigned sub=a->profile;
 for(unsigned j=0;j<sizeof fire_facts/sizeof *fire_facts;j++){const FireFact*f=fire_facts+j;int fire=0;
 if(f->sub==sub){if(sub==0)fire=age==90;else if(sub==1||sub==3){int interval=rr_rank_interval(&g->road,60);fire=(f->tick==30&&age==30)||(f->tick==0&&age>0&&age%(unsigned)interval==0);}else if(sub!=13)fire=age==f->tick;}
 if((sub==10||sub==12)&&f->sub==7&&age>=f->tick)fire=(age-f->tick)%128==0;
 if(fire)emit(g,a,f);
 }
}
static void move_shots(Game*g){for(int i=0;i<128;i++)if(g->shots[i].state){if(g->shots[i].spec->update_callback==1&&!campaign_homing_step_timed(g->shot_x[i],g->shot_y[i],g->homing_x,g->homing_y,g->shot_age[i],g->shot_age_previous[i]!=(int)g->shot_age[i],g->shots[i].state==1,&g->shot_vx[i],&g->shot_vy[i],&g->shot_speed[i])){g->status=3;return;}g->shot_age_previous[i]=g->shot_age[i];if(!rst_tick_unsigned(&g->shot_age[i],&g->shot_age_fraction[i],g->frame_scale)){g->status=3;return;}float div=g->shots[i].state==2?8:1;g->shot_x[i]+=g->shot_vx[i]*g->frame_scale/div;g->shot_y[i]+=g->shot_vy[i]*g->frame_scale/div;if((g->shots[i].state==2&&++g->hit_age[i]>=8)||g->shot_y[i]<-48||g->shot_y[i]>496||g->shot_x[i]<-32||g->shot_x[i]>416)g->shots[i].state=0;}}
static void shoot(Game*g,Input in){if(g->tick<20||g->death_timer||g->special_bomb)return;if(g->shot_timer<0&&in.fire){g->shot_timer=0;g->shot_timer_fraction=0;g->shot_timer_previous=-999;}if(g->shot_timer<0)return;int old[128];for(int i=0;i<128;i++)old[i]=g->shots[i].state;if(g->shot_timer_previous!=g->shot_timer)g->shot_count+=(unsigned)bd_spawn(g->shots,g->focus,g->power,g->shot_timer);for(int i=0;i<128;i++)if(!old[i]&&g->shots[i].state){const BdShotSpec*s=g->shots[i].spec;g->shot_birth_tick[i]=g->tick;++g->feedback.shot_generation[i];g->shot_age[i]=0;g->shot_age_fraction[i]=0;g->shot_age_previous[i]=-999;g->shot_speed[i]=s->speed;g->shot_extreme[i]=g->focus?1:-1;g->shot_x[i]=g->x+s->x;g->shot_y[i]=g->y+s->y;float a=s->angle,speed=s->speed;if(s->source_option){g->shot_x[i]=g->option_x+s->x;g->shot_y[i]=g->option_y+s->y;OtEnemy t=g->lastword_stage?campaign_lastword_target(g,g->option.target):g->stage==8?campaign_extra_target(g,g->option.target):g->stage>=6?campaign_final_target(g,g->option.target):g->stage==5?campaign_stage5_target(g,g->option.target):g->stage==4?campaign_stage4b_target(g,g->option.target):g->stage==3?campaign_stage3_target(g,g->option.target):g->stage==2?campaign_stage2_target(g,g->option.target):option_enemy(rr_find(&g->road,g->option.target));OtVec v;ot_birth(&g->option,&t,(OtVec){g->shot_x[i],g->shot_y[i]},a,speed,&v,&a);g->shot_vx[i]=v.x;g->shot_vy[i]=v.y;}else {g->shot_vx[i]=cosf(a)*speed;g->shot_vy[i]=sinf(a)*speed;}g->hit_age[i]=0;}g->shot_timer_previous=g->shot_timer;if(!rst_tick(&g->shot_timer,&g->shot_timer_fraction,g->frame_scale)){g->status=3;return;}if(g->shot_timer>=20){g->shot_timer=in.fire?0:-1;g->shot_timer_fraction=0;g->shot_timer_previous=-999;}}
static int end_familiar_index(const Game*g,unsigned id){for(unsigned k=0;k<REP_FAMILIARS;k++)if(g->end_familiar_ids[k]==id)return (int)k;return -1;}
static int damage_actor(Game*g,rr_actor*a,int boss){
 unsigned j=(unsigned)(a-g->road.actors);g->damage_bomb_tick[j]=g->tick;g->damage_bomb_hit[j]=campaign_core_bomb_active(g);
 if(!a->active||a->pending)return 0;
 int fi=end_familiar_index(g,a->id);
 rep_actor*ra=g->boss_kind==2&&boss?&g->endboss.main:fi>=0?&g->endboss.familiars[fi]:0;
 rbc_state*b=current_boss(g);
 campaign_feedback_target(g,j,a->id,a->motion.world.x,a->motion.world.y,boss,ra?ra->youkai_aligned:0);
 if(ra&&(ra->youkai_aligned||ra->no_sprite))return 0;
 if(a->parent&&g->youkai)return 0;
 int accepts=ra?ra->accepts_damage:!boss||g->midboss.boss.sub==16;
 float hx=ra?ra->hitbox.x/2:boss?24:12,hy=ra?ra->hitbox.y/2:boss?24:12;
 int total=0;int calculate=campaign_core_damage_ticked(g)&&!(active_spell(g)&&a->parent&&campaign_core_bomb_active(g));
 if(calculate&&accepts)for(int i=0;i<128;i++){
  BdShot*shot=g->shots+i;if(shot->state!=1)continue;
  if(fabsf(g->shot_x[i]-a->motion.world.x)<=hx+shot->spec->width/2&&fabsf(g->shot_y[i]-a->motion.world.y)<=hy+shot->spec->height/2){int orbs=rca_damage_drain(&g->gauge,&g->hit_accumulator[j],g->shot_extreme[i]);if(orbs<0){g->status=3;return 0;}for(int n=0;n<orbs;n++)spawn_item(g,RI_TIME,RI_TIME_RISING,g->shot_x[i],g->shot_y[i]);total+=bd_contact(shot,campaign_core_bomb_active(g));campaign_core_shot_contact(g,(unsigned)i,a->motion.world.y);++g->hit_contacts;}
 }
 if(calculate&&accepts&&!rca_damage_end(&g->hit_accumulator[j],total)){g->status=3;return 0;}int bomb_hit=campaign_core_bomb_active(g);if(calculate&&accepts)total+=campaign_core_bomb_damage(g,a->motion.world.x,a->motion.world.y,hx*2,hy*2,accepts,&bomb_hit);g->damage_bomb_hit[j]=bomb_hit;total=bd_gauge_damage(total,rca_extreme_youkai(&g->gauge));if(total>0)g->items.score+=10*((total>70?70:total)/5);
 int timer=boss?b->damage_reduction:ra?ra->damage_reduction:g->shield[j];
 int damageable=boss?b->damageable:ra?ra->damageable:1;
 int d=bd_enemy_hp_loss(total,damageable,g->boss_kind==2&&g->endboss.boss.spell_id>=0,bomb_hit,campaign_core_bomb_damage_enabled(g),a->parent!=0,timer,boss);
 campaign_feedback_damage(g,total,d,boss?b->hp:(int)a->hp,active_spell(g),boss?&b->life_threshold:NULL,boss?1:0);
 if(total&&timer)++g->shield_hits;
 /* Same eligible acceptsDamage scan that selects source tailPosition0.
    Boss wins, nearest horizontal boss; otherwise greatest world Y wins. */
 if(accepts){if(boss){if(!g->homing_boss_valid||fabsf(g->homing_x-g->x)>fabsf(a->motion.world.x-g->x)){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}g->homing_boss_valid=1;}
 if(!g->homing_boss_valid&&g->homing_y<a->motion.world.y){g->homing_x=a->motion.world.x;g->homing_y=a->motion.world.y;}}
 OtEnemy candidate=option_enemy(a),retained=option_enemy(rr_find(&g->road,g->option.target));candidate.accepts_damage=accepts;ot_candidate(&g->option,&candidate,&retained,g->x,0);
 if(d){
  g->damage+=d;
  if(a->parent){rr_actor*p=rr_find(&g->road,a->parent);if(p){int isboss=p->id==g->boss_id;
   int loss=bd_parent_hp_loss(d,campaign_core_bomb_active(g),isboss?b->damage_reduction:g->shield[p-g->road.actors],isboss,isboss?b->hp:p->hp,isboss?b->life_threshold:0);
   if(isboss){b->hp-=loss;p->hp=b->hp;}else{p->hp-=loss;if(!p->hp)rr_remove(&g->road,p->id,RR_DEATH);}
  }}
  if(!boss&&a->active){
   if(d>=a->hp){unsigned dead=a->id,k=0;while(k<8&&g->familiar_ids[k]!=dead)++k;
    rr_remove(&g->road,dead,RR_DEATH);
    if(fi>=0){g->endboss.familiars[fi].hp=0;rep_remove_familiar_reason(&g->endboss,(unsigned)fi,REP_REMOVE_HOST);}
    else if(k<8)rmp_remove_familiar(&g->midboss,k);
   }else {a->hp-=d;if(ra)ra->hp=a->hp;}
  }
 }
 if(a->active&&!boss&&!ra&&g->shield[j]>0)--g->shield[j];
 return d;
}
static int boss_damage(void*v,const rbc_state*b){Game*g=v;rr_actor*a=rr_find(&g->road,b->entity);if(!a)return -1;a->motion=*current_motion(g);return damage_actor(g,a,1);}
/* Local road projection exposes one slot, allowing one real unified pool scan. */
void rr_step_actor(rr_world*,unsigned);
static void enemy_collision(Game*g,rr_actor*a){
 int boss=a->id==g->boss_id;
 int collision=boss?(g->boss_kind==2?g->endboss.main.collision:g->midboss.boss.sub==16):1;
 float rx=boss?16.825f:8.825f,ry=boss&&g->boss_kind==2?11.225f:rx;
 int fi=end_familiar_index(g,a->id);
 if(fi>=0)collision=g->endboss.familiars[fi].collision&&!g->endboss.familiars[fi].youkai_aligned;
 if(a->active&&!a->parent&&collision&&!g->invuln&&!g->death_timer&&fabsf(a->motion.world.x-g->x)<=rx&&fabsf(a->motion.world.y-g->y)<=ry){player_miss(g);}
}
static void sync_end_familiars(Game*g){
 for(unsigned k=0;k<REP_FAMILIARS;k++){
  rep_familiar*f=&g->endboss.familiars[k];rr_actor*a=rr_find(&g->road,g->end_familiar_ids[k]);
  if(!a||!f->active)continue;
  a->motion=f->motion;a->age=f->age;a->hp=f->hp>0?(unsigned)f->hp:0;
  a->parent=f->linked?g->boss_id:0;g->shield[a-g->road.actors]=f->damage_reduction;
 }
}
static void scan_enemies(Game*g){
 g->midboss.player=(rb_vec){g->x,g->y};g->endboss.player=(rb_vec){g->x,g->y};g->endboss.player_youkaimode=g->youkai;
 for(unsigned j=rr_index_next(&g->road,0);j<RR_CAPACITY;j=rr_index_next(&g->road,j+1)){
  g->scan_slot=j;rr_actor*a=g->road.actors+j;if(!a->active)continue;
  if(a->pending){rr_remove(&g->road,a->id,a->pending_reason);continue;}
  if(a->id==g->boss_id){
   if(g->boss_kind==2&&!g->endboss.boss.active){
    if(!rep_tick_visual(&g->endboss)){g->status=3;return;}
    if(!g->endboss.main.active){rr_remove(&g->road,a->id,RR_SCRIPT_END);continue;}
   }else if(!rbc_tick_with_damage(current_boss(g),boss_damage,g,g->boss_kind==2&&g->endboss.pause_timer&&(g->special_bomb||g->player_state!=0))){g->status=3;return;}
   if(g->boss_kind==2){
    sync_end_familiars(g);
    /* Source sub50 writes LIFE=0 after unregister. Generic death runs in this
       same actor scan; the later stored t3010 TERMINATE is unreachable here. */
    if(!g->endboss.boss.active&&g->endboss.main.hp<=0&&!g->endboss.main.no_death){
     /* Generic source mode0 death uses the same gauge/drop/orb order. */
     campaign_feedback_death(g,j,a->id,g->endboss.motion.world.x,g->endboss.motion.world.y,1,g->endboss.main.youkai_aligned,0,0);
     rca_gauge_add(&g->gauge,g->focus?200:-200,0);
     drop_items(g,-2,g->boss_drop_power,g->boss_drop_point,g->endboss.motion.world.x,g->endboss.motion.world.y);g->boss_drop_power=g->boss_drop_point=0;
     if(rca_death_orbs(&g->gauge,0))spawn_item(g,RI_TIME,RI_AUTOCOLLECT,g->endboss.motion.world.x,g->endboss.motion.world.y);
     source_event(g,SE_SCRIPT_ACTOR_DEATH,a->id,1,g->endboss.motion.world.x,g->endboss.motion.world.y);
     g->endboss.main.active=0;rr_remove(&g->road,a->id,RR_SCRIPT_END);continue;
    }
   }
   if(a->active){a->motion=*current_motion(g);a->hp=current_boss(g)->hp;a->age=current_boss(g)->age;enemy_collision(g,a);}
   continue;
  }
  int fi=end_familiar_index(g,a->id);
  if(fi>=0){
   rep_familiar*f=&g->endboss.familiars[fi];
   if(g->phase_death[j])f->hp=0;
   if(!rep_tick_familiar(&g->endboss,(unsigned)fi)){g->status=3;return;}
   sync_end_familiars(g);
   if(a->active){enemy_collision(g,a);damage_actor(g,a,0);}
   if(!rep_finish_familiar(&g->endboss,(unsigned)fi)){g->status=3;return;}
   sync_end_familiars(g);continue;
  }
  if(a->profile==19||a->profile==20){
   unsigned k=0;while(k<8&&g->familiar_ids[k]!=a->id)++k;
   if(k==8||!rmp_tick_familiar(&g->midboss,k)){g->status=3;return;}
   a->motion=g->midboss.familiars[k].motion;a->age=g->midboss.familiars[k].age;
  }else {enemy_fire(g,a,a->age);rr_step_actor(&g->road,j);}
  if(a->active){if(g->phase_death[j])rr_remove(&g->road,a->id,RR_DEATH);else {enemy_collision(g,a);damage_actor(g,a,0);}}
 }
 g->scan_slot=RR_CAPACITY-1; /* Empty trailing slots had this final value. */
 ++g->road.tick;
}
/* Same descriptor supplies collision and read-only visual diagnostics. */
static RcaPlayer player_collision_shape(const Game*g){return (RcaPlayer){{g->x,g->y},.825f,1.4f,g->player_state};}
int game_player_collision_shape(const Game *g,RcaPlayer *out){
 if(!g||!out)return 0;
 *out=player_collision_shape(g);return 1;
}
/* Rewards and miss handling are uncommon; do not reserve their locals and
 * callee-saved registers for every bullet which has no contact. */
static __attribute__((noinline)) void collision_effects(Game*g,rb_bullet*b,int graze,int cancel_count,int cancel_type,int die,int despawn){
 if(graze){campaign_core_rank_event(g,6);RcaGrazeReward reward=rca_award_graze(&g->gauge,g->youkai,active_boss_present(g),active_spell(g),g->items.gauge_suppression_timer>0);g->items.score+=reward.score;for(int q=0;q<reward.apex_requests;q++)spawn_item(g,RI_TIME_APEX,RI_AUTOCOLLECT,b->position.x,b->position.y);}
 for(int q=0;q<cancel_count;q++)spawn_item(g,cancel_type,RI_AUTOCOLLECT,b->position.x,b->position.y);if(die)player_miss(g);if(despawn)b->state=5;
}
int campaign_core_external_collision(Game*g,rb_bullet*b,unsigned char*grazed,unsigned*despawn_calls,int disabled,float full_x,float full_y,unsigned age){
 if(!g||!b||!grazed||!despawn_calls)return -1;
 if(!b->state||g->stress_no_player)return 0;
 if(b->state==5){int done=rca_despawn_done(b->type,b->color,*despawn_calls,0,0);if(done<0){g->status=3;return -1;}++*despawn_calls;return done;}
 if(b->state==1&&!disabled){
  RcaBullet rb={.position={b->position.x,b->position.y},.full_x=full_x,.full_y=full_y,.age=(int)age,.cancel_immune=(b->flags&4096)!=0,.grazed=*grazed};
  RcaPlayer rp=player_collision_shape(g);
  RcaCollision hit=rca_bullet_step_managed(&rb,&rp,&g->cancels);*grazed=(unsigned char)rb.grazed;
  if(!hit.valid){g->status=3;return -1;}
  if(hit.graze||hit.cancel_count||hit.die||hit.despawn){
   unsigned serial=b->age;if(serial!=age)b->age=age;
   collision_effects(g,b,hit.graze,hit.cancel_count,hit.cancel_type,hit.die,hit.despawn);
   if(serial!=age)b->age=serial;
  }
 }
 return g->status?-1:0;
}
int campaign_core_collision_at_age(Game*g,unsigned i,rb_bullet*b,unsigned generation,int disabled,float full_x,float full_y,unsigned age){
 if(i>=RB_CAPACITY||!b){g->status=3;return -1;}if(!b->state)return 0;
 if(g->bullet_identity[i]!=generation){g->bullet_identity[i]=generation;g->bullet_despawn_calls[i]=0;}
 if(b->state==5){int done=rca_despawn_done(b->type,b->color,g->bullet_despawn_calls[i],0,0);if(done<0){g->status=3;return -1;}++g->bullet_despawn_calls[i];return done;}
 if(b->state==1&&!disabled){
  RcaBullet rb={.position={b->position.x,b->position.y},.full_x=full_x,.full_y=full_y,.age=(int)age,.cancel_immune=(b->flags&4096)!=0,.grazed=g->bullet_grazed[i]};
 RcaPlayer rp=player_collision_shape(g);
  RcaCollision hit=rca_bullet_step_managed(&rb,&rp,&g->cancels);if(g->bullet_grazed[i]!=(unsigned char)rb.grazed)g->bullet_grazed[i]=(unsigned char)rb.grazed;
 if(!hit.valid){g->status=3;return -1;}
  if(hit.graze||hit.cancel_count||hit.die||hit.despawn){
   /* Keep the original age visible to reward/clear/miss callbacks. The common
      no-contact path needs no temporary writes to the write-through pool. */
   unsigned serial=b->age;int override=serial!=age;if(override)b->age=age;
   collision_effects(g,b,hit.graze,hit.cancel_count,hit.cancel_type,hit.die,hit.despawn);
   if(override)b->age=serial;
  }
 
 }return g->status?-1:0;
}
int campaign_core_collision(Game*g,unsigned i,rb_bullet*b,unsigned generation,int disabled,float full_x,float full_y){
 return campaign_core_collision_at_age(g,i,b,generation,disabled,full_x,full_y,b?b->age:0);
}
static int bullet_visit(void*v,unsigned i){Game*g=v;rb_bullet*b=g->bullets.base.bullets+i;if(!b->state)return 1;
 if(b->state!=5){rbt2_metrics metrics;if(!rbt2_sprite_metrics(b->type,b->color,&metrics)){g->status=3;return 0;}int cull=rbt2_should_cull(&g->bullets,i,rbt2_inside_playfield(b,metrics.width,metrics.height));if(cull<0){g->status=3;return 0;}if(cull){rbt2_release(&g->bullets,i);return 1;}}
 float size;if(!rca_bullet_size(b->type,&size)){g->status=3;return 0;}
 int result=campaign_core_collision(g,i,b,g->bullets.extra[i].sprite_generation,0,size,size);if(result>0)rbt2_release(&g->bullets,i);return result>=0;
}
void campaign_core_setup_pool(Game*g,rb_pool*p){p->context=g;p->random=rng;p->spawn_done=spawn_done;p->sound=sound;}

void game_step(Game*g,Input in){campaign_feedback_begin(g);if(g->lastword_stage&&g->status==5){int edge=in.advance&&!g->previous_advance;g->previous_advance=in.advance;if(edge&&!campaign_lastword_retry(g,campaign_lastword_memory_bytes()))g->status=3;return;}if(g->status)return;campaign_dialogue_tick();if(g->items.score>=10000000000LL)g->items.score=9999999990LL;if(g->lastword_stage){g->previous_advance=in.advance;if(campaign_dialogue_waiting(g))return;campaign_lastword_step(g,in);return;}if(g->stage==8){campaign_extra_step(g,in);return;}if(g->stage>=6){campaign_final_step(g,in);return;}if(g->stage==5){campaign_stage5_step(g,in);return;}if(g->stage==4){campaign_stage4b_step(g,in);return;}if(g->stage==3){campaign_stage3_step(g,in);return;}if(g->stage==2){campaign_stage2_step(g,in);return;}
 GP_BEGIN;
 g->advance_pressed=in.advance&&!g->previous_advance;g->previous_advance=in.advance!=0;
 if(g->dialogue_started&&g->dialogue_finished<2&&!campaign_dialogue_waiting(g)&&
    (!g->dialogue_finished||(g->boss_kind==2&&g->endboss.motion.remaining==0))){
  ++g->dialogue_finished;source_event(g,SE_DIALOGUE_SKIP,g->boss_id,g->dialogue_finished,0,0);
 }
campaign_core_bomb_shake(g,0);if(g->status)return;
in.dx=(in.dx>0)-(in.dx<0);in.dy=(in.dy>0)-(in.dy<0);
 if(!g->stress_no_player){
 if(!rca_cancel_tick(&g->cancels)){g->status=3;return;}campaign_core_bomb_player(g,&in,(g->dialogue_started&&g->dialogue_finished<2)||g->ending_started);if(g->status)return;update_player_life(g);if(g->status)return;
 if(g->player_state!=1&&g->player_state!=2){ot_focus(&g->option,in.focus);g->focus=g->option.focus;g->focus_frames=g->option.focus_frames;g->youkai=g->option.youkai;}
 if(g->player_state!=1&&g->player_state!=2&&!g->special_bomb){float speed=g->focus?2:4;if(in.dx&&in.dy)speed*=.7071067811865475f;g->x=clampf(g->x+in.dx*speed,8,376);g->y=clampf(g->y+in.dy*speed,16,432);}

 if((g->dialogue_started&&g->dialogue_finished<2)||g->ending_started)in.fire=0;
 if(in.fire&&!g->death_timer&&!g->special_bomb&&g->shot_timer<0){g->shot_timer=0;g->shot_timer_fraction=0;g->shot_timer_previous=-999;}
 }
 GP_TICK(0);
 if(!g->stress_no_player){
 OtEnemy tracked=option_enemy(rr_find(&g->road,g->option.target));
 if(g->player_state!=1&&g->player_state!=2)ot_update_dt(&g->option,(OtVec){g->x,g->y},g->shot_timer,in.fire,&tracked,g->frame_scale);
 g->option_x=g->option.position.x;g->option_y=g->option.position.y;g->option_vx=g->option.velocity.x;g->option_vy=g->option.velocity.y;
 if(g->player_state!=1&&g->player_state!=2&&!rst_gauge_tick(&g->gauge,&g->gauge_ramp_fraction,&g->gauge_delay_fraction,(g->dialogue_started&&g->dialogue_finished<2)||g->ending_started,g->focus_frames,g->shot_timer,g->focus,g->frame_scale))g->status=3;
 }
 GP_TICK(1);
 g->road.player=(rm_vec){g->x,g->y};g->power=g->items.power;if(!g->stress_no_player){if(!g->deathbomb_freeze)move_shots(g);shoot(g,in);}if(!g->deathbomb_freeze)campaign_core_enemy_begin(g,(g->dialogue_started&&g->dialogue_finished<2)||g->ending_started);if(!g->deathbomb_freeze)rs_step(&g->schedule);if(g->status)return;
 GP_TICK(2);
 g->homing_x=g->homing_y=-999;g->homing_boss_valid=0;if(!g->deathbomb_freeze){scan_enemies(g);campaign_core_enemy_end(g);}
 GP_TICK(3);
 g->spell_clock.capture_valid=g->endboss.boss.capture_valid;RiPlayer sp=item_player(g);ri_spell_clock_update_dt(&g->spell_clock,&g->items,&sp,g->endboss.motion.world.x,g->endboss.motion.world.y,0,g->deathbomb_freeze,0,g->frame_scale);
 /* Verified raw etama scripts76/77 loop without Delete/Stop; see receipt. */
 campaign_core_bomb_effects(g);ri_spell_effect_update_dt(&g->spell_clock,g->deathbomb_freeze,1,g->frame_scale);
 GP_TICK(4);
 if(!g->deathbomb_freeze){RiPlayer ip=item_player(g);ri_step_dt(&g->items,&ip,g->frame_scale);rca_gauge_add(&g->gauge,g->items.gauge_delta,0);g->power=g->items.power;g->lives=g->items.lives;
 g->items.completeness|=RI_C_GAUGE|RI_C_DAMAGE|RI_C_GRAZE|RI_C_KILL|RI_C_FAMILIAR|RI_C_CANCEL|RI_C_DEATH|RI_C_SPELL;
 

 GP_TICK(5);
 if(campaign_bullet_step(&g->bullets,1,0,bullet_visit,g)!=RB_OK)g->status=3;
 if(g->bullet_suppression>0)--g->bullet_suppression;

  } /* source BulletManager/item freeze gate */
 GP_TICK(6);
 campaign_core_result_update(g);
 if(g->ending_started){
  ri_autocollect(&g->items);
  if(g->exit.results_started&&!rbc_result_update(&g->exit,in.fire!=0))g->status=3;
  if(!campaign_message_step(&g->ending,g->advance_pressed,0))g->status=3;
  if(g->ending.results&&!g->exit.results_started){campaign_core_result_start(g);
   int start=g->clock_time*30+660;
   g->clock_time+=g->items.booked_orbs>=ri_last_spell_threshold(0,1)?1:2;
   if(!rbc_show_results(&g->exit,start,g->clock_time*30+660))g->status=3;
  }
  if(g->exit.transition_state==2){
   if(g->clock_time>=12){g->status=6;g->stage_cleared=0;g->exit.next_stage=0;g->exit.transition_state=1;}else if(!rbc_consume_transition(&g->exit,0,0,g->clock_time))g->status=3;
   else {g->stage_cleared=1;g->status=4;} /* stage2 adapter must explicitly accept next */
  }
 }
 if(g->road.error||g->schedule.error||g->items.error)g->status=3;
 GP_TICK(7);
 ++g->tick;
}
static const rb_pool*active_bullet_pool(const Game*g){return g->lastword_stage?campaign_lastword_pool(g):g->stage==8?campaign_extra_pool(g):g->stage>=6?campaign_final_pool(g):g->stage==5?campaign_stage5_pool(g):g->stage==4?campaign_stage4b_pool(g):g->stage==3?campaign_stage3_pool(g):&g->bullets.base;}
/* Legal-input-only predictive controller. It never writes simulation state. */
static Input advanced_controller(const Game*g,float target){
 Input best={0,0,1,0,1,0};float bestscore=-1e30f;const rb_pool*pool=active_bullet_pool(g);
 for(int focus=0;focus<=1;focus++)for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
  float speed=focus?2:4;if(dx&&dy)speed*=.7071067811865475f;
  float nx=clampf(g->x+dx*speed,8,376),ny=clampf(g->y+dy*speed,16,432);
  float score=-.08f*fabsf(nx-target)-.015f*fabsf(ny-390)+(g->option.target?.2f:-.02f)*focus;
  for(unsigned i=0;i<RB_CAPACITY;i++){const rb_bullet*b=&pool->bullets[i];if(!b->state||b->state==5)continue;
   float size=4;rca_bullet_size(b->type,&size);float half=size*.5f+2.0f;
   float worst=0;
   for(int t=1;t<=21;t+=2){float move=t<6?t:6;float px=clampf(g->x+dx*speed*move,8,376),py=clampf(g->y+dy*speed*move,16,432);
    float bx=b->position.x+b->velocity.x*t,by=b->position.y+b->velocity.y*t;
    float ax=fmaxf(0,fabsf(bx-px)-half),ay=fmaxf(0,fabsf(by-py)-half),d2=ax*ax+ay*ay;
    float risk=(d2<1?2000.0f:70.0f/(d2+1))/(1+.1f*t);if(risk>worst)worst=risk;
   }score-=worst;
  }
  if(g->stage==3||g->stage==4){const rl_pool*lp=g->stage==4?&campaign_stage4b_program(g)->lasers:&campaign_stage3_program(g)->lasers;if(lp)for(unsigned li=0;li<RL_CAPACITY;li++){const rl_laser*l=&lp->laser[li];if(!l->in_use)continue;rl_vec a,b;rl_endpoints(l,&a,&b);float vx=b.x-a.x,vy=b.y-a.y,den=vx*vx+vy*vy;float t=den>0?clampf(((nx-a.x)*vx+(ny-a.y)*vy)/den,0,1):0;float qx=nx-a.x-vx*t,qy=ny-a.y-vy*t;float d=fmaxf(0,sqrtf(qx*qx+qy*qy)-l->d.width*.5f-2);score-=d<1?2000:70/(d*d+1);}}
  if(nx<16||nx>368||ny<240)score-=2;if(score>bestscore){bestscore=score;best.dx=dx;best.dy=dy;best.focus=focus;}
 }return best;
}
Input game_autopilot(const Game*g){Input best={0,0,1,0,0,0};float bestscore=-1e30f;float target=192;float nearest=1e30f;for(unsigned j=0;j<RR_CAPACITY;j++){const rr_actor*a=g->road.actors+j;if(a->active&&!a->parent&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}
 if(g->stage==2){const rsp_state*p=campaign_stage2_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<RSP_ACTORS;j++){const rsp_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}}
 if(g->stage==3){const r3p_state*p=campaign_stage3_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<R3P_ACTORS;j++){const r3p_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}}
 if(g->stage==3){const r3p_state*p=campaign_stage3_program(g);if(p)for(unsigned j=0;j<R3P_ACTORS;j++){const r3p_actor*a=&p->actors[j];if(a->active&&a->boss_slot>=0&&a->accepts_damage){target=a->motion.world.x;break;}}}
 if(g->stage==4){const r4b_state*p=campaign_stage4b_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<R4B_ACTORS;j++){const r4b_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}if(p)for(unsigned j=0;j<R4B_ACTORS;j++){const r4b_actor*a=&p->actors[j];if(a->active&&a->boss_slot>=0&&a->accepts_damage){target=a->motion.world.x;break;}}}
 if(g->stage==5){const r5p_state*p=campaign_stage5_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<R5P_ACTORS;j++){const r5p_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}if(p)for(unsigned j=0;j<R5P_ACTORS;j++){const r5p_actor*a=&p->actors[j];if(a->active&&a->boss_slot>=0&&a->accepts_damage){target=a->motion.world.x;break;}}}
 if(g->stage==8){const rxp_state*p=campaign_extra_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<RXP_ACTORS;j++){const rxp_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}if(p)for(unsigned j=0;j<RXP_ACTORS;j++){const rxp_actor*a=&p->actors[j];if(a->active&&a->boss_slot>=0&&a->accepts_damage){target=a->motion.world.x;break;}}}
 if(g->stage>=6){const r6p_state*p=campaign_final_program(g);nearest=1e30f;if(p)for(unsigned j=0;j<R6P_ACTORS;j++){const r6p_actor*a=&p->actors[j];if(a->active&&!a->linked&&a->motion.world.y<g->y){float d=fabsf(a->motion.world.x-g->x)+.2f*fabsf(a->motion.world.y-g->y);if(d<nearest){nearest=d;target=a->motion.world.x;}}}if(p)for(unsigned j=0;j<R6P_ACTORS;j++){const r6p_actor*a=&p->actors[j];if(a->active&&a->boss_slot>=0&&a->accepts_damage){target=a->motion.world.x;break;}}}
 if(g->stage>=2)return advanced_controller(g,target);
 for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){float speed=(dx&&dy)?2.828427076f:4,x=clampf(g->x+dx*speed,8,376),y=clampf(g->y+dy*speed,16,432);float score=-.10f*fabsf(x-target)-.10f*fabsf(y-380);for(unsigned i=0;i<RB_CAPACITY;i++){const rb_bullet*b=active_bullet_pool(g)->bullets+i;if(!b->state)continue;for(int t=0;t<24;t+=4){float bx=b->position.x+b->velocity.x*t,by=b->position.y+b->velocity.y*t;float d2=(bx-x)*(bx-x)+(by-y)*(by-y);score-=1300/(d2+10);}}if(g->stage==3){const r3p_state*p=campaign_stage3_program(g);if(p)for(unsigned li=0;li<RL_CAPACITY;li++){const rl_laser*l=&p->lasers.laser[li];if(!l->in_use)continue;rl_vec a,b;rl_endpoints(l,&a,&b);float vx=b.x-a.x,vy=b.y-a.y,den=vx*vx+vy*vy;float t=den>0?clampf(((x-a.x)*vx+(y-a.y)*vy)/den,0,1):0;float qx=x-a.x-vx*t,qy=y-a.y-vy*t;float d=fmaxf(0,sqrtf(qx*qx+qy*qy)-l->d.width*.5f);score-=4500/(d*d+10);}}if(x<20||x>364||y<250)score-=10;if(score>bestscore){bestscore=score;best.dx=dx;best.dy=dy;}}
 /* Focus is ordinary legal input; no HP/life/state editing. */
 best.focus=g->tick%600>=480;
 if(g->stage>=2)best.advance=1;
 if(g->ending_started&&!g->previous_advance)best.advance=1;
 if(g->dialogue_started&&!g->previous_advance&&(!g->dialogue_finished||(g->dialogue_finished==1&&g->boss_kind==2&&g->endboss.motion.remaining==0)))best.advance=1;
 return best;}
void game_dump(FILE*f,const Game*g,Input in){unsigned active_transform=0;for(unsigned k=0;k<RB_CAPACITY;k++)if(g->bullets.base.bullets[k].state&&g->bullets.transforms[k].active)++active_transform;if(g->stage==3)active_transform=campaign_stage3_active_transforms(g);if(g->stage==4)active_transform=campaign_stage4b_active_transforms(g);if(g->stage==5)active_transform=campaign_stage5_active_transforms(g);if(g->stage>=6)active_transform=campaign_final_active_transforms(g);if(g->stage==8)active_transform=campaign_extra_active_transforms(g);if(g->lastword_stage)active_transform=campaign_lastword_active_transforms(g);fprintf(f,"{\"tick\":%u,\"status\":%u,\"player\":{\"x\":%.4f,\"y\":%.4f,\"focus\":%d,\"lives\":%d,\"invuln\":%d,\"death_timer\":%d},\"input\":{\"dx\":%d,\"dy\":%d,\"fire\":%d,\"focus\":%d,\"advance\":%d},\"kills\":%u,\"damage\":%u,\"misses\":%u,\"withdrawals\":%u,\"shield_hits\":%u,\"shot_count\":%u,\"last_kill\":{\"tick\":%u,\"x\":%.3f,\"y\":%.3f},\"enemies\":[",g->tick,g->status,g->x,g->y,g->focus,g->lives,g->invuln,g->death_timer,in.dx,in.dy,in.fire,in.focus,in.advance,g->kills,g->damage,g->misses,g->withdrawals,g->shield_hits,g->shot_count,g->last_kill_tick,g->last_kill_x,g->last_kill_y);int comma=0;if(g->stage>=6){const r6p_state*p=campaign_final_program(g);if(p)for(unsigned j=0;j<R6P_ACTORS;j++){const r6p_actor*a=&p->actors[j];if(a->active)fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%d,\"parent\":%u,\"shield\":%d}",comma++?",":"",a->generation,a->sub,a->motion.world.x,a->motion.world.y,a->hp,a->parent,a->damage_reduction);}}else if(g->stage==5){const r5p_state*p=campaign_stage5_program(g);if(p)for(unsigned j=0;j<R5P_ACTORS;j++){const r5p_actor*a=&p->actors[j];if(a->active)fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%d,\"parent\":%u,\"shield\":%d}",comma++?",":"",a->generation,a->sub,a->motion.world.x,a->motion.world.y,a->hp,a->parent,a->damage_reduction);}}else if(g->stage==4){const r4b_state*p=campaign_stage4b_program(g);if(p)for(unsigned j=0;j<R4B_ACTORS;j++){const r4b_actor*a=&p->actors[j];if(a->active)fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%d,\"parent\":%u,\"shield\":%d}",comma++?",":"",a->generation,a->sub,a->motion.world.x,a->motion.world.y,a->hp,a->parent,a->damage_reduction);}}else if(g->stage==3){const r3p_state*p=campaign_stage3_program(g);if(p)for(unsigned j=0;j<R3P_ACTORS;j++){const r3p_actor*a=&p->actors[j];if(a->active)fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%d,\"parent\":%u,\"shield\":%d}",comma++?",":"",a->generation,a->sub,a->motion.world.x,a->motion.world.y,a->hp,a->parent,a->damage_reduction);}}else if(g->stage==2){const rsp_state*p=campaign_stage2_program(g);if(p)for(unsigned j=0;j<RSP_ACTORS;j++){const rsp_actor*a=&p->actors[j];if(a->active)fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%d,\"parent\":%u,\"shield\":%d}",comma++?",":"",a->generation,a->sub,a->motion.world.x,a->motion.world.y,a->hp,a->parent,a->damage_reduction);}}else for(unsigned j=0;j<RR_CAPACITY;j++){const rr_actor*a=g->road.actors+j;if(a->active){fprintf(f,"%s{\"id\":%" PRIu32 ",\"sub\":%u,\"x\":%.4f,\"y\":%.4f,\"hp\":%u,\"parent\":%" PRIu32 ",\"shield\":%d}",comma++?",":"",a->id,a->profile,a->motion.world.x,a->motion.world.y,a->hp,a->parent,g->shield[j]);}}fprintf(f,"],\"midboss\":{\"active\":%d,\"sub\":%d,\"hp\":%d,\"age\":%" PRIu32 ",\"timer\":%" PRIu32 ",\"kills\":%u,\"timeouts\":%u,\"unregisters\":%u,\"pending_rewards\":%u},\"lanes\":[%" PRIu32 ",%" PRIu32 "],\"bullets\":[",g->midboss.boss.active,g->midboss.boss.sub,g->midboss.boss.hp,g->midboss.boss.age,g->midboss.boss.boss_timer,g->midboss_kills,g->midboss_timeouts,g->midboss_unregisters,g->pending_reward_events,g->schedule.lanes[0].tick,g->schedule.lanes[1].tick);comma=0;for(unsigned i=0;i<RB_CAPACITY;i++){const rb_bullet*b=active_bullet_pool(g)->bullets+i;if(b->state)fprintf(f,"%s{\"x\":%.4f,\"y\":%.4f,\"type\":%d,\"color\":%d,\"state\":%u}",comma++?",":"",b->position.x,b->position.y,b->type,b->color,b->state);}fprintf(f,"],\"transform_active\":%u,\"midboss_shot_events\":%u,\"stop_reason\":\"%s\",\"boss_position\":{\"x\":%.4f,\"y\":%.4f,\"spawn_tick\":%u,\"end_tick\":%u},\"source_events\":[",active_transform,g->midboss.shots,g->status==1?"LAST_SPELL_TIME_ORB_STATE_UNKNOWN":g->status==2?"PLAYER_GAME_OVER":g->status==3?"ERROR":g->status==4?(g->stage>=6?"SOURCE_FINAL_END_STAGE":"SOURCE_STAGE_RESULT_TRANSITION"):g->status==5?(g->lastword_stage?"SOURCE_LASTWORD_RETRY_MENU":"LAST_SPELL_SPECIAL_BOMB_UNIMPLEMENTED"):g->status==6?"CLOCK_TIME_LIMIT_END":"RUNNING",(g->boss_kind==2?g->endboss.motion:g->midboss.motion).world.x,(g->boss_kind==2?g->endboss.motion:g->midboss.motion).world.y,g->boss_spawn_tick,g->boss_end_tick);for(unsigned k=0;k<g->source_event_count;k++){const SourceEvent*e=&g->source_events[k];fprintf(f,"%s{\"tick\":%u,\"kind\":%u,\"entity\":%u,\"count\":%u,\"x\":%.4f,\"y\":%.4f}",k?",":"",e->tick,e->kind,e->entity,e->count,e->x,e->y);}fprintf(f,"],\"endboss\":{\"active\":%d,\"sub\":%d,\"hp\":%d,\"age\":%" PRIu32 ",\"timer\":%" PRIu32 ",\"kills\":%u,\"timeouts\":%u,\"life_transitions\":%u,\"unregisters\":%u,\"shot_events\":%u,\"error\":%d,\"error_offset\":%u,\"error_opcode\":%u},\"dialogue\":{\"adapter\":\"EXPLICIT_ADVANCE_SKIP\",\"started\":%u,\"advances\":%u},\"script_clear_kills\":%u,\"items_power_collection\":\"SOURCE_PROJECTION\",\"lastspell_eligibility\":\"SEE_PROGRESSION_STATE\",\"chain_cancel_regions\":\"SOURCE_NUMERIC_PROJECTION\",\"legacy_shots\":[",g->endboss.boss.active,g->endboss.boss.sub,g->endboss.boss.hp,g->endboss.boss.age,g->endboss.boss.boss_timer,g->endboss_kills,g->endboss_timeouts,g->endboss_life_transitions,g->endboss_unregisters,g->endboss.shots,g->endboss.error,g->endboss.error_offset,g->endboss.error_opcode,g->dialogue_started,g->dialogue_finished,g->script_clear_kills);fprintf(f,"],\"progression\":{\"stage\":%d,\"source_stage_index\":%d,\"power\":%d,\"gauge\":%d,\"graze\":%" PRIu32 ",\"booked_orbs\":%d,\"pending_orbs\":%d,\"field_orbs\":%u,\"ledger_complete_mask\":%u,\"lastspell_state\":%d,\"lastspell_threshold\":%d,\"stage_cleared\":%d,\"items_spawned\":%u,\"items_collected\":%u,\"items_lost\":%u},\"items\":[",g->stage,g->source_stage_index,g->power,g->gauge.gauge,g->gauge.graze_stage,g->items.booked_orbs,g->items.pending_orbs,ri_field_orbs(&g->items),g->items.completeness,g->lastspell_state,ri_last_spell_threshold(g->source_stage_index,1),g->stage_cleared,g->items.spawned,g->items.collected,g->items.lost);
 comma=0;for(int k=g->items.head;k>=0;k=g->items.item[k].next){const RiItem*i=g->items.item+k;fprintf(f,"%s{\"x\":%.4f,\"y\":%.4f,\"type\":%d,\"state\":%u}",comma++?",":"",i->x,i->y,i->type,i->state);}fprintf(f,"],\"stage2_runtime\":");
 if(g->stage==2){const rsp_state*p=campaign_stage2_program(g);const rsh_state*t=campaign_stage2_timeline(g);const rsm_state*m=campaign_stage2_message(g);const CampaignStage2Visual*v=campaign_stage2_visual(g);
 fprintf(f,"{\"error\":%d,\"error_offset\":%u,\"error_opcode\":%u,\"spawns\":%u,\"shots\":%u,\"clock\":[%u,%u],\"timeline_error\":%d,\"message_error\":%d,\"message_index\":%d,\"message_pc\":%u,\"darkness_alpha\":%d,\"darkness_radius\":%.4f,\"pulse_remaining\":%u,\"next_stage\":%d}",p->error,p->error_offset,p->error_opcode,p->spawned,p->shots,t->clock[0],t->clock[1],t->error,m->error,m->index,m->pc,v->darkness_alpha,v->darkness_radius,v->pulse_remaining,g->exit.next_stage);
  }else fputs("null",f);fprintf(f,",\"stage3_runtime\":");
 if(g->stage==3){const r3p_state*p=campaign_stage3_program(g);const r3h_state*t=campaign_stage3_timeline(g);const r3m_state*m=campaign_stage3_message(g);const CampaignStage3Visual*v=campaign_stage3_visual(g);
 fprintf(f,"{\"error\":%d,\"error_offset\":%u,\"error_opcode\":%u,\"spawns\":%u,\"shots\":%u,\"clock\":[%u,%u],\"timeline_error\":%d,\"message_error\":%d,\"next_stage\":%d,\"laser_full_returns\":%u,\"lasers\":[",p->error,p->error_offset,p->error_opcode,p->spawned,p->shots,t->clock[0],t->clock[1],t->error,m->error,g->exit.next_stage,p->laser_full_returns);
 int lc=0;for(unsigned li=0;li<RL_CAPACITY;li++){const rl_laser*l=&p->lasers.laser[li];if(l->in_use){rl_vec a,b;rl_endpoints(l,&a,&b);fprintf(f,"%s{\"x1\":%.4f,\"y1\":%.4f,\"x2\":%.4f,\"y2\":%.4f,\"width\":%.4f,\"state\":%d,\"color\":%u}",lc++?",":"",a.x,a.y,b.x,b.y,l->draw_width,l->state,l->d.color);}}
 fprintf(f,"],\"probes\":[");for(unsigned pi=0;pi<v->laser_probe_count;pi++){const rl_rect*r=&v->laser_probes[pi];fprintf(f,"%s{\"x\":%.4f,\"y\":%.4f,\"w\":%.4f,\"h\":%.4f,\"angle\":%.6f,\"graze\":%d}",pi?",":"",r->center.x,r->center.y,r->size.x,r->size.y,r->angle,r->graze);}fprintf(f,"]}");
 }else fputs("null",f);fprintf(f,",\"stage4b_runtime\":");
 if(g->stage==4){const r4b_state*p=campaign_stage4b_program(g);const r4h_state*t=campaign_stage4b_timeline(g);const r4m_state*m=campaign_stage4b_message(g);const CampaignStage4BVisual*v=campaign_stage4b_visual(g);
 fprintf(f,"{\"error\":%d,\"error_offset\":%u,\"error_opcode\":%u,\"spawns\":%u,\"shots\":%u,\"clock\":[%u,%u],\"timeline_error\":%d,\"message_error\":%d,\"next_stage\":%d,\"lasers\":[",p->error,p->error_offset,p->error_opcode,p->spawned,p->shots,t->clock[0],t->clock[1],t->error,m->error,g->exit.next_stage);
 int lc=0;for(unsigned li=0;li<RL_CAPACITY;li++){const rl_laser*l=&p->lasers.laser[li];if(l->in_use){rl_vec a,b;rl_endpoints(l,&a,&b);fprintf(f,"%s{\"x1\":%.4f,\"y1\":%.4f,\"x2\":%.4f,\"y2\":%.4f,\"width\":%.4f,\"state\":%d,\"color\":%u}",lc++?",":"",a.x,a.y,b.x,b.y,l->draw_width,l->state,l->d.color);}}
 fprintf(f,"],\"probes\":[");for(unsigned pi=0;pi<v->laser_probe_count;pi++){const rl_rect*r=&v->laser_probes[pi];fprintf(f,"%s{\"x\":%.4f,\"y\":%.4f,\"w\":%.4f,\"h\":%.4f,\"angle\":%.6f,\"graze\":%d}",pi?",":"",r->center.x,r->center.y,r->size.x,r->size.y,r->angle,r->graze);}fprintf(f,"]}");
 }else fputs("null",f);fprintf(f,",\"shots\":[");
 comma=0;for(int i=0;i<128;i++)if(g->shots[i].state)fprintf(f,"%s{\"x\":%.4f,\"y\":%.4f,\"state\":%d,\"slot\":%d,\"birth_tick\":%u,\"vx\":%.6f,\"vy\":%.6f,\"source_option\":%d}",comma++?",":"",g->shot_x[i],g->shot_y[i],g->shots[i].state,i,g->shot_birth_tick[i],g->shot_vx[i],g->shot_vy[i],g->shots[i].spec->source_option);fprintf(f,"],\"option\":{\"x\":%.6f,\"y\":%.6f,\"vx\":%.6f,\"vy\":%.6f,\"target\":%" PRIu32 ",\"lifecycle\":%d,\"behavior\":%d,\"timer\":%d,\"focus_frames\":%d,\"youkai\":%d,\"acquisitions\":%u,\"clears\":%u,\"unknown_candidates\":%u}",g->option_x,g->option_y,g->option_vx,g->option_vy,g->option.target,g->option.lifecycle,g->option.behavior,g->option.timer,g->option.focus_frames,g->option.youkai,g->option.acquisitions,g->option.clears,g->option.unknown_candidates);RcaPlayer shape=player_collision_shape(g);fprintf(f,",\"player_collision\":{\"shape\":\"aabb\",\"scope\":\"ordinary_bullet_player_shape\",\"x\":%.6f,\"y\":%.6f,\"half_x\":%.6f,\"half_y\":%.6f,\"player_state\":%d,\"geometry_valid\":%s,\"contact_can_kill\":%s}",shape.position.x,shape.position.y,shape.hurt_half,shape.hurt_half,shape.state,rca_player_valid(&shape)?"true":"false",rca_player_contact_can_kill(&shape)?"true":"false");campaign_visual_dump(f,g);campaign_feedback_dump(f,g);fputs("}\n",f);}

/* Shared source systems, stage2 owns its actor and frame assembly. */
void campaign_core_life(Game*g){if(g->lastword_stage)campaign_lastword_life(g);else update_player_life(g);}
void campaign_core_shots(Game*g,Input in){if(g->lastword_stage){if(!g->deathbomb_freeze)move_shots(g);if(campaign_lastword_shots_ready(g))shoot(g,in);return;}if(!g->deathbomb_freeze)move_shots(g);if((g->stage!=2||campaign_stage2_shots_ready(g))&&(g->stage!=3||campaign_stage3_shots_ready(g))&&(g->stage!=4||campaign_stage4b_shots_ready(g))&&(g->stage!=5||campaign_stage5_shots_ready(g))&&(g->stage==8?campaign_extra_shots_ready(g):(g->stage<6||campaign_final_shots_ready(g))))shoot(g,in);}
rb_status campaign_core_emit(Game*g,const rb_descriptor*d,const rbt_program*t,rb_vec o){return g->lastword_stage?campaign_lastword_emit(g,d,t,o):g->stage==8?campaign_extra_emit(g,d,t,o):g->stage>=6?campaign_final_emit(g,d,t,o):g->stage==5?campaign_stage5_emit(g,d,t,o):g->stage==4?campaign_stage4b_emit(g,d,t,o):g->stage==3?campaign_stage3_emit(g,d,t,o):emit_source(g,d,t,o,(rb_vec){g->x,g->y},1);}
unsigned campaign_core_clear(Game*g,int mode,int despawn){return source_bullet_clear(g,mode,despawn);}
int campaign_core_bullet_visit(void*v,unsigned i){return bullet_visit(v,i);}
void campaign_core_miss(Game*g){player_miss(g);}

void campaign_core_phase_outcome(Game*g,const rbc_event*e){if(!g||!e)return;if(e->kind!=RBC_DEATH&&e->kind!=RBC_TIMEOUT&&e->kind!=RBC_LIFE_TRANSITION)return;g->last_phase_kind=e->kind;g->last_phase_stage=g->stage;g->last_phase_sub=e->sub;g->last_phase_entity=e->entity;g->last_phase_tick=g->tick;++g->phase_sequence;}

void campaign_core_spell_history_begin(Game*g,int card){g->challenge_run.replay=g->route_profile.replay!=0;g->challenge_token=cp_spell_begin(&g->challenge_run,card);if(!g->challenge_token)g->status=3;}
void campaign_core_spell_history_end(Game*g,int captured){g->challenge_run.replay=g->route_profile.replay!=0;if(g->spell_clock.active){cp_spell_end_bonus(&g->challenge_run,g->challenge_token,captured,g->items.spell_bonus_progress);g->challenge_token=0;}}

extern int campaign_stage2_finish_wait(Game *);
extern int campaign_stage3_finish_wait(Game *);
extern int campaign_stage4b_finish_wait(Game *);
extern int campaign_stage5_finish_wait(Game *);
int campaign_finish_stage_wait(Game *g)
{
 if(!g||g->status||!g->ending_started||g->stage<1||g->stage>5)return 0;
 int ok=1;
 switch(g->stage){
 case 1:
  for(unsigned n=0;n<8192&&g->ending.active&&!g->ending.results&&!g->ending.halted;n++)
   if(!campaign_message_step(&g->ending,1,1))return 0;
  ok=!g->ending.error&&(g->ending.results||!g->ending.active);break;
 case 2:ok=campaign_stage2_finish_wait(g);break;
 case 3:ok=campaign_stage3_finish_wait(g);break;
 case 4:ok=campaign_stage4b_finish_wait(g);break;
 case 5:ok=campaign_stage5_finish_wait(g);break;
 }
 if(!ok||g->status)return 0;
 /* Preserve the native once-only result credit before finishing its display. */
 campaign_core_result_update(g);if(g->status)return 0;
 if(g->exit.results_started){
  for(unsigned n=0;n<512&&g->exit.transition_state!=2;n++)
   if(!rbc_result_update(&g->exit,1))return 0;
  if(g->exit.transition_state!=2)return 0;
 }
 return 1;
}

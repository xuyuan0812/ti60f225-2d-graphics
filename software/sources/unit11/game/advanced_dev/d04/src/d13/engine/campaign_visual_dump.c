/* Read-only export through public APIs. No private host casts or simulation. */
#include "campaign_visual_dump.h"
#include <inttypes.h>
#include "campaign_stage2.h"
#include "campaign_stage3.h"
#include "campaign_stage4b.h"
#include "campaign_stage5.h"
#include "campaign_final.h"
#include "campaign_extra.h"
#ifdef CAMPAIGN_LASTWORD_ENABLED
#include "campaign_lastword.h"
#endif
#include "../d07/campaign_bombs.h"
static void lasers(FILE*f,const rl_pool*p){
 fputs(",\"lasers\":[",f);int comma=0;
 if(p)for(unsigned i=0;i<RL_CAPACITY;i++){const rl_laser*l=p->laser+i;if(!l->in_use)continue;rl_vec a,b;rl_endpoints(l,&a,&b);
 fprintf(f,"%s{\"x1\":%.6f,\"y1\":%.6f,\"x2\":%.6f,\"y2\":%.6f,\"width\":%.6f,\"alpha\":%u,\"hide_cap\":%u,\"state\":%d,\"color\":%u}",comma++?",":"",a.x,a.y,b.x,b.y,l->draw_width,l->alpha,l->hide_cap,l->state,l->d.color);}
 fputc(']',f);
}
static void probes(FILE*f,const rl_rect*p,unsigned n){
 fputs(",\"probes\":[",f);
 for(unsigned i=0;i<n;i++){const rl_rect*r=p+i;fprintf(f,"%s{\"x\":%.6f,\"y\":%.6f,\"w\":%.6f,\"h\":%.6f,\"origin_x\":%.6f,\"origin_y\":%.6f,\"angle\":%.9f,\"graze\":%d}",i?",":"",r->center.x,r->center.y,r->size.x,r->size.y,r->origin.x,r->origin.y,r->angle,r->graze);}
 fputc(']',f);
}
static void actor(FILE*f,int*comma,unsigned generation,unsigned sub,rm_vec pos,int hp,int boss,int hidden,const rbc_state*c,int starting){
 fprintf(f,"%s{\"id\":%u,\"sub\":%u,\"x\":%.6f,\"y\":%.6f,\"hp\":%d,\"boss\":%d,\"no_sprite\":%d,\"timer\":%" PRIu32 ",\"timer_limit\":%d,\"phase_starting_life\":%d}",(*comma)++?",":"",generation,sub,pos.x,pos.y,hp,boss>=0,hidden,c->boss_timer,c->timer_limit,starting);
}
#define ACTORS(P,N,START) do{int comma=0;fputs(",\"actors\":[",f);for(unsigned i=0;i<(N);i++){const __typeof__((P)->actors[0])*a=&(P)->actors[i];if(a->active)actor(f,&comma,a->generation,a->sub,a->motion.world,a->hp,a->boss_slot,a->no_sprite,&a->control,(START));}fputc(']',f);}while(0)
#define BASIC(V) fprintf(f,",\"darkness_alpha\":%d,\"darkness_radius\":%.6f,\"pulse_remaining\":%u",(V)->darkness_alpha,(V)->darkness_radius,(V)->pulse_remaining)
#define EX(V) fprintf(f,",\"screen_effect_counter\":%d,\"shake_remaining\":%u",(V)->screen_effect_counter,(V)->shake_remaining)
#define EFFECTS(V) do{fputs(",\"effects\":[",f);for(unsigned i=0;i<(V)->effect_count;i++){const __typeof__((V)->effects[0])*e=&(V)->effects[i];fprintf(f,"%s{\"index\":%d,\"counter\":%d,\"pulse_frames\":%d,\"pulse_color\":%" PRIu32 ",\"shake_mode\":%d,\"shake_a\":%d,\"shake_b\":%d,\"shake_frames\":%d}",i?",":"",e->index,e->counter,e->pulse_frames,e->pulse_color,e->shake_mode,e->shake_a,e->shake_b,e->shake_frames);}fputc(']',f);}while(0)
static void pulse_layers(FILE*f,const CampaignPulse*p,unsigned n){
 fputs(",\"pulse_layers\":[",f);
 for(unsigned i=0;i<n;i++)fprintf(f,"%s{\"alpha\":%d,\"color\":%" PRIu32 ",\"timer\":%d,\"fraction\":%.4f,\"duration\":%d,\"repeats\":%d}",i?",":"",p[i].alpha,p[i].color,p[i].timer,p[i].fraction,p[i].duration,p[i].repeats);
 fputc(']',f);
}
void campaign_visual_dump(FILE*f,const Game*g){
 const char*phase="NONE";unsigned pt=0;int ps=-1;
 if(g->last_phase_stage==g->stage){phase=g->last_phase_kind==RBC_DEATH?"PHASE_END":g->last_phase_kind==RBC_TIMEOUT?"TIMEOUT":g->last_phase_kind==RBC_LIFE_TRANSITION?"THRESHOLD":"NONE";pt=g->last_phase_tick;ps=g->last_phase_sub;}
 fprintf(f,",\"visual_contract\":{\"version\":2,\"mode\":\"%s\",\"stage\":%d,\"frame_scale\":%.8f,\"deathbomb_freeze\":%d,\"phase_result\":\"%s\",\"phase_tick\":%u,\"phase_sub\":%d,\"phase_event_kind\":%d,\"phase_entity\":%u,\"phase_stage\":%d,\"phase_sequence\":%u,\"ending_started\":%d",g->stage==9?"LAST_WORD":g->stage==8?"EXTRA":"NORMAL",g->stage,g->frame_scale,g->deathbomb_freeze,phase,pt,ps,g->last_phase_kind,g->last_phase_entity,g->last_phase_stage,g->phase_sequence,g->ending_started);
 if(g->stage==2){
  const rsp_state*p=campaign_stage2_program(g);const CampaignStage2Visual*v=campaign_stage2_visual(g);
  if(p&&v){BASIC(v);pulse_layers(f,v->pulse_layers,v->pulse_count);ACTORS(p,RSP_ACTORS,0);fprintf(f,",\"death_dissolve_mode\":%d",campaign_stage2_time_stop(g));}
 }else if(g->stage==3){
  const r3p_state*p=campaign_stage3_program(g);const CampaignStage3Visual*v=campaign_stage3_visual(g);
  if(p&&v){BASIC(v);ACTORS(p,R3P_ACTORS,0);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);fprintf(f,",\"death_dissolve_mode\":%d",campaign_stage3_time_stop(g));}
 }else if(g->stage==4){
  const r4b_state*p=campaign_stage4b_program(g);const CampaignStage4BVisual*v=campaign_stage4b_visual(g);
  if(p&&v){BASIC(v);pulse_layers(f,v->pulse_layers,v->pulse_count);EX(v);EFFECTS(v);ACTORS(p,R4B_ACTORS,a->phase_starting_life);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);fprintf(f,",\"death_dissolve_mode\":%d",campaign_stage4b_time_stop(g));}
 }else if(g->stage==5){
  const r5p_state*p=campaign_stage5_program(g);const CampaignStage5Visual*v=campaign_stage5_visual(g);
  if(p&&v){BASIC(v);EX(v);EFFECTS(v);ACTORS(p,R5P_ACTORS,a->phase_starting_life);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);fprintf(f,",\"background_tint\":%" PRIu32 ",\"phase\":%d,\"phase_mask\":%u,\"death_dissolve_mode\":%d",v->background_tint,v->phase,v->phase_mask,campaign_stage5_time_stop(g));}
 }else if(g->stage==6||g->stage==7){
  const r6p_state*p=campaign_final_program(g);const CampaignFinalVisual*v=campaign_final_visual(g);const r6h_state*t=campaign_final_timeline(g);
  if(p&&v&&t){BASIC(v);EX(v);ACTORS(p,R6P_ACTORS,a->phase_starting_life);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);
   fprintf(f,",\"route\":\"%s\",\"clock\":[%u,%u,%u,%u],\"death_dissolve_mode\":%d,\"background_tint\":%" PRIu32 ",\"pulse_alpha\":%d,\"pulse_color\":4294967295,\"shake_x\":%.6f,\"shake_y\":%.6f,\"ending\":{\"transition_state\":%d,\"game_cleared\":%d,\"next_supervisor\":%d,\"setup_in_progress\":%d},\"results\":{\"power\":%d,\"orbs\":%d,\"points\":%u,\"graze\":%u,\"bonus\":%lld}",p->route==R6P_ROUTE_6A?"A":"B",t->clock[0],t->clock[1],t->clock[2],t->clock[3],campaign_final_time_stop(g),v->background_tint,v->pulse_alpha,v->shake_x,v->shake_y,t->finish.transition_state,t->finish.game_cleared,t->finish.next_supervisor,t->finish.setup_in_progress,v->result_power,v->result_orbs,v->result_points,v->result_graze,(long long)v->result_bonus);
  }
 }else if(g->stage==8){
  const rxp_state*p=campaign_extra_program(g);const CampaignExtraVisual*v=campaign_extra_visual(g);const rxh_state*t=campaign_extra_timeline(g);
  if(p&&v&&t){BASIC(v);EX(v);ACTORS(p,RXP_ACTORS,a->phase_starting_life);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);
   fprintf(f,",\"clock\":[%u,%u,%u,%u],\"death_dissolve_mode\":%d,\"background_tint\":%" PRIu32 ",\"pulse_alpha\":%d,\"pulse_color\":4294967295,\"shake_x\":%.6f,\"shake_y\":%.6f,\"captured_spellcards\":%d,\"next_supervisor\":%d",t->clock[0],t->clock[1],t->clock[2],t->clock[3],campaign_extra_time_stop(g),v->background_tint,v->pulse_alpha,v->shake_x,v->shake_y,p->captured_spellcards,v->next_supervisor);
   int comma=0;fputs(",\"damage_regions\":[",f);
   for(unsigned i=0;i<RXP_ACTORS;i++){const rxp_actor*a=&p->actors[i];if(!a->active)continue;
    fprintf(f,"%s{\"actor\":%u,\"kind\":\"primary\",\"x\":%.6f,\"y\":%.6f,\"w\":%.6f,\"h\":%.6f,\"accepts_damage\":%d,\"configured_only\":true}",comma++?",":"",a->generation,a->motion.world.x,a->motion.world.y,a->hitbox.x,a->hitbox.y,a->accepts_damage);
    if(a->secondary_hitbox.x>0)fprintf(f,",{\"actor\":%u,\"kind\":\"secondary\",\"x\":%.6f,\"y\":%.6f,\"w\":%.6f,\"h\":%.6f,\"accepts_damage\":%d,\"configured_only\":true}",a->generation,a->motion.world.x,a->motion.world.y,a->secondary_hitbox.x,a->secondary_hitbox.y,a->accepts_damage);
   }fputc(']',f);
   comma=0;fputs(",\"actor_geometry\":[",f);
   for(unsigned i=0;i<RXP_ACTORS;i++){if(!p->actors[i].active)continue;CampaignExtraGeometry geo;if(campaign_extra_geometry(g,i,&geo))fprintf(f,"%s{\"id\":%u,\"bank\":%d,\"script\":%d,\"width\":%.6f,\"height\":%.6f}",comma++?",":"",p->actors[i].generation,geo.bank,geo.script,geo.width,geo.height);}fputc(']',f);

  }

#ifdef CAMPAIGN_LASTWORD_ENABLED
 }else if(g->stage==9){
  const rwp_state*p=campaign_lastword_program(g);const CampaignLastwordVisual*v=campaign_lastword_visual(g);const rwh_state*t=campaign_lastword_timeline(g);
  if(p&&v&&t){BASIC(v);EX(v);ACTORS(p,RWP_ACTORS,a->phase_starting_life);lasers(f,&p->lasers);probes(f,v->laser_probes,v->laser_probe_count);
   fprintf(f,",\"clock\":[%u,%u,%u,%u],\"time_stop\":%d,\"scripted_freeze\":%d,\"death_dissolve_mode\":%d,\"background_tint\":%" PRIu32 ",\"pulse_alpha\":%d,\"pulse_color\":4294967295,\"shake_x\":%.6f,\"shake_y\":%.6f,\"next_supervisor\":%d",t->clock[0],t->clock[1],t->clock[2],t->clock[3],p->scripted_freeze,p->scripted_freeze,p->death_dissolve_mode,v->background_tint,v->pulse_alpha,v->shake_x,v->shake_y,v->next_supervisor);
   int tc=0;fputs(",\"actor_trails\":[",f);
   for(unsigned i=0;i<RWP_ACTORS;i++){CampaignLastwordTrail tr;if(!campaign_lastword_trail(g,i,&tr))continue;
    fprintf(f,"%s{\"id\":%u,\"flags\":%d,\"stride\":%d,\"collision_length\":%d,\"positions\":[",tc++?",":"",p->actors[i].generation,tr.flags,tr.stride,p->actors[i].trail_collision);
    for(int j=0;j<tr.count;j++){fprintf(f,"%s[%.6f,%.6f]",j?",":"",tr.positions[j].x,tr.positions[j].y);}fputs("]}",f);
   }fputc(']',f);
   unsigned attempts=0,captures=0;int history_outcome=0;campaign_lastword_history(g,&attempts,&captures,&history_outcome);
   const char*outcome=p->outcome==RWP_OUTCOME_CAPTURED?"CAPTURED":p->outcome==RWP_OUTCOME_FAILED?"FAILED":"PENDING";
   fprintf(f,",\"challenge\":{\"current_spell\":%d,\"display_number\":%d,\"source_stage\":%d,\"outcome\":\"%s\",\"failure_pending\":%d,\"retry_requested\":%d,\"retry_menu\":%d,\"warp_barrier_stopped\":%d,\"attempts\":%u,\"captures\":%u,\"history_outcome\":%d}",p->current_spell,p->challenge?p->challenge->display_number:0,p->current_stage,outcome,p->failure_pending,p->retry_requested,v->retry_menu,v->warp_barrier_stopped,attempts,captures,history_outcome);
   int comma=0;fputs(",\"damage_regions\":[",f);
   for(unsigned i=0;i<RWP_ACTORS;i++){const rwp_actor*a=&p->actors[i];if(!a->active)continue;
    fprintf(f,"%s{\"actor\":%u,\"kind\":\"primary\",\"x\":%.6f,\"y\":%.6f,\"w\":%.6f,\"h\":%.6f,\"accepts_damage\":%d,\"configured_only\":true}",comma++?",":"",a->generation,a->motion.world.x,a->motion.world.y,a->hitbox.x,a->hitbox.y,a->accepts_damage);
    if(a->secondary_hitbox.x>0)fprintf(f,",{\"actor\":%u,\"kind\":\"secondary\",\"x\":%.6f,\"y\":%.6f,\"w\":%.6f,\"h\":%.6f,\"accepts_damage\":%d,\"configured_only\":true}",a->generation,a->motion.world.x,a->motion.world.y,a->secondary_hitbox.x,a->secondary_hitbox.y,a->accepts_damage);
   }fputc(']',f);
   comma=0;fputs(",\"actor_geometry\":[",f);
   for(unsigned i=0;i<RWP_ACTORS;i++){if(!p->actors[i].active)continue;CampaignLastwordGeometry geo;if(campaign_lastword_geometry(g,i,&geo))fprintf(f,"%s{\"id\":%u,\"bank\":%d,\"script\":%d,\"width\":%.6f,\"height\":%.6f}",comma++?",":"",p->actors[i].generation,geo.bank,geo.script,geo.width,geo.height);}fputc(']',f);

  }

#endif
 }else if(g->stage==1){
  fprintf(f,",\"death_dissolve_mode\":%d",g->endboss.stage_time_stop);int comma=0;fputs(",\"actors\":[",f);
  for(unsigned i=0;i<RR_CAPACITY;i++){const rr_actor*a=&g->road.actors[i];if(!a->active)continue;const rbc_state*c=g->boss_kind==2?&g->endboss.boss:&g->midboss.boss;
   if(a->id==g->boss_id&&c->active)actor(f,&comma,a->id,(unsigned)c->sub,a->motion.world,c->hp,0,0,c,0);
   else{rbc_state z={0};actor(f,&comma,a->id,a->profile,a->motion.world,a->hp,-1,0,&z,0);}
  }fputc(']',f);
 }
 const rb_pool*pool=
#ifdef CAMPAIGN_LASTWORD_ENABLED
 g->stage==9?campaign_lastword_pool(g):
#endif
 g->stage==8?campaign_extra_pool(g):(g->stage==6||g->stage==7)?campaign_final_pool(g):g->stage==5?campaign_stage5_pool(g):g->stage==4?campaign_stage4b_pool(g):g->stage==3?campaign_stage3_pool(g):&g->bullets.base;
 fputs(",\"bullets\":[",f);int comma=0;
 if(pool)for(unsigned i=0;i<RB_CAPACITY;i++){const rb_bullet*b=&pool->bullets[i];if(!b->state)continue;int phase=0,additive=0,disabled=0,offset=0,alpha=255;float w=0,h=0;
  if(g->stage==5){CampaignStage5BulletVisual v;if(campaign_stage5_bullet_visual(g,i,&v)){phase=v.phase;additive=v.additive;disabled=v.collision_disabled;offset=v.sprite_offset;alpha=v.alpha;w=v.width;h=v.height;}}
  else if(g->stage==6||g->stage==7){CampaignFinalBulletVisual v;if(campaign_final_bullet_visual(g,i,&v)){phase=v.phase;additive=v.additive;disabled=v.collision_disabled;offset=v.sprite_offset;alpha=v.alpha;w=v.width;h=v.height;}}
  else if(g->stage==8){CampaignExtraBulletVisual v;if(campaign_extra_bullet_visual(g,i,&v)){phase=v.phase;additive=v.additive;disabled=v.collision_disabled;offset=v.sprite_offset;alpha=v.alpha;w=v.width;h=v.height;}}
#ifdef CAMPAIGN_LASTWORD_ENABLED
  else if(g->stage==9){CampaignLastwordBulletVisual v;if(campaign_lastword_bullet_visual(g,i,&v)){phase=v.phase;additive=v.additive;disabled=v.collision_disabled;offset=v.sprite_offset;alpha=v.alpha;w=v.width;h=v.height;}}
#endif
  fprintf(f,"%s{\"slot\":%u,\"x\":%.6f,\"y\":%.6f,\"type\":%d,\"color\":%d,\"angle\":%.9f,\"vx\":%.6f,\"vy\":%.6f,\"state\":%u,\"phase\":%d,\"additive\":%d,\"collision_disabled\":%d,\"sprite_offset\":%d,\"alpha\":%d,\"width\":%.6f,\"height\":%.6f}",comma++?",":"",i,b->position.x,b->position.y,b->type,b->color,b->angle,b->velocity.x,b->velocity.y,b->state,phase,additive,disabled,offset,alpha,w,h);
 }fputc(']',f);
 fprintf(f,",\"spell_accounting\":{\"active\":%d,\"capture_valid\":%d,\"timeout_spell\":%d,\"time_remaining\":%d,\"time_fraction\":%.6f,\"bonus_progress\":%u,\"bonus_counter\":%u,\"bonus_limit\":%u,\"bonus_award\":%u,\"bonus_pending\":%u,\"run_captures\":%u}",g->spell_clock.active,g->spell_clock.capture_valid,g->spell_clock.timeout_spell,g->spell_clock.time_remaining,g->spell_clock.remaining_fraction,g->items.spell_bonus_progress,g->items.spell_bonus_counter,g->items.spell_bonus_limit,g->items.spell_bonus_award,g->items.spell_bonus_pending,g->items.run_captures);
 fprintf(f,",\"rank\":%d,\"subrank\":%d,\"bomb_stock\":%d,\"score\":%lld",g->rank_state.rank,g->rank_state.subrank,g->items.bombs,(long long)g->items.score);
 if(g->bombs){const BbState*b=&g->bombs->state;fprintf(f,",\"bomb\":{\"active\":%d,\"variant\":%d,\"timer\":%d,\"duration\":%d,\"orbs\":[",b->active,b->variant,b->timer.current,b->duration);comma=0;
  for(unsigned i=0;i<16;i++){const BbOrb*o=&b->orb[i];if(o->state)fprintf(f,"%s{\"state\":%d,\"x\":%.6f,\"y\":%.6f,\"angle\":%.8f,\"finish_timer\":%d}",comma++?",":"",o->state,o->x,o->y,o->angle,o->finish);}
  fputs("],\"barriers\":[",f);comma=0;for(unsigned i=0;i<4;i++){const BbBarrier*r=&b->barrier[i];if(r->active)fprintf(f,"%s{\"x\":%.6f,\"y\":%.6f,\"radius\":%.6f,\"thickness\":%.6f,\"angle\":%.8f,\"timer\":%d,\"rotating\":%d}",comma++?",":"",r->x,r->y,r->radius,r->thickness,r->angle,r->timer.current,r->rotating);}fputs("]}",f);
 }
 fprintf(f,",\"stage_results\":{\"started\":%d,\"display_timer\":%d,\"display_current\":%d,\"display_target\":%d,\"transition_state\":%d,\"next_stage\":%d}}",g->exit.results_started,g->exit.display_timer,g->exit.display_current,g->exit.display_target,g->exit.transition_state,g->exit.next_stage);
}

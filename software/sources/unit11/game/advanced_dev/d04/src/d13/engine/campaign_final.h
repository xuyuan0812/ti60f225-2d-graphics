#ifndef CAMPAIGN_FINAL_H
#define CAMPAIGN_FINAL_H
#include <stddef.h>
#include "playable.h"
#include "../d18/final_stage_host.h"
#include "../d18/message6.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignFinal CampaignFinal;
size_t campaign_final_memory_bytes(void);
size_t campaign_final_heap_bytes(void);
int campaign_final_begin(Game *,size_t total_memory_budget);
void campaign_final_destroy(Game *);
void campaign_final_step(Game *,Input);
int campaign_final_spell_active(const Game *);
int campaign_final_shots_ready(const Game *);
int campaign_final_time_stop(const Game *);
void campaign_final_invalidate_capture(Game *);
void campaign_final_force_dissolve(Game *,int finished);
int campaign_final_boss_present(const Game *);
OtEnemy campaign_final_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {unsigned actor,generation,opcode,argc;float args[14];rb_vec origin;} CampaignFinalPresentation;
typedef struct {int script,bank;float width,height;} CampaignFinalGeometry;
typedef struct {CampaignFinalPresentation presentation[1024];unsigned presentation_count;rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;r6p_event effects[64],last_effect;unsigned effect_count;unsigned shake_remaining;int screen_effect_counter;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;uint32_t background_tint;int result_power,result_orbs;unsigned result_points,result_graze;int64_t result_bonus;int last_control_kind,last_phase_outcome,last_phase_sub;unsigned last_phase_tick,control_counts[9];int pulse_alpha;float shake_x,shake_y;} CampaignFinalVisual;
int campaign_final_geometry(const Game *,unsigned slot,CampaignFinalGeometry *);
const CampaignFinalVisual *campaign_final_visual(const Game *);
const r6p_state *campaign_final_program(const Game *);
const r6h_state *campaign_final_timeline(const Game *);
const r6m_state *campaign_final_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_final_host_wired(void);
rb_pool *campaign_final_pool(const Game *);
unsigned campaign_final_active_transforms(const Game *);
rb_status campaign_final_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_final_clear(Game *,int,int);
void campaign_core_setup_pool(Game *,rb_pool *);
int campaign_core_collision(Game *,unsigned,rb_bullet *,unsigned,int,float,float);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
typedef struct {int phase,additive,collision_disabled,sprite_offset,alpha,alpha_timer;float width,height;} CampaignFinalBulletVisual;
int campaign_final_bullet_visual(const Game*,unsigned,CampaignFinalBulletVisual*);
#endif

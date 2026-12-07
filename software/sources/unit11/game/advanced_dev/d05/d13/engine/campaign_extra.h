#ifndef CAMPAIGN_EXTRA_H
#define CAMPAIGN_EXTRA_H
#include <stddef.h>
#include "playable.h"
#include "../d17/extra_timeline.h"
#include "message_extra.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignExtra CampaignExtra;
size_t campaign_extra_memory_bytes(void);
size_t campaign_extra_heap_bytes(void);
int campaign_extra_begin(Game *,size_t total_memory_budget,int direct_showcase);
void campaign_extra_destroy(Game *);
void campaign_extra_step(Game *,Input);
int campaign_extra_spell_active(const Game *);
int campaign_extra_shots_ready(const Game *);
int campaign_extra_time_stop(const Game *);
void campaign_extra_invalidate_capture(Game *);
void campaign_extra_force_dissolve(Game *,int finished);
int campaign_extra_boss_present(const Game *);
OtEnemy campaign_extra_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {unsigned actor,generation,opcode,argc;float args[14];rb_vec origin;} CampaignExtraPresentation;
typedef struct {int script,bank;float width,height;} CampaignExtraGeometry;
typedef struct {CampaignExtraPresentation presentation[1024];unsigned presentation_count;rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;rxp_event effects[64],last_effect;unsigned effect_count;unsigned shake_remaining;int screen_effect_counter;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;uint32_t background_tint;int result_power,result_orbs;unsigned result_points,result_graze;int64_t result_bonus;int last_control_kind,last_phase_outcome,last_phase_sub;unsigned last_phase_tick,control_counts[9];int pulse_alpha,next_supervisor;float shake_x,shake_y;} CampaignExtraVisual;
int campaign_extra_geometry(const Game *,unsigned slot,CampaignExtraGeometry *);
const CampaignExtraVisual *campaign_extra_visual(const Game *);
const rxp_state *campaign_extra_program(const Game *);
const rxh_state *campaign_extra_timeline(const Game *);
const rxm_state *campaign_extra_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_extra_host_wired(void);
rb_pool *campaign_extra_pool(const Game *);
unsigned campaign_extra_active_transforms(const Game *);
rb_status campaign_extra_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_extra_clear(Game *,int,int);
void campaign_core_setup_pool(Game *,rb_pool *);
int campaign_core_collision(Game *,unsigned,rb_bullet *,unsigned,int,float,float);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
typedef struct {int phase,additive,collision_disabled,sprite_offset,alpha,alpha_timer;float width,height;} CampaignExtraBulletVisual;
int campaign_extra_bullet_visual(const Game*,unsigned,CampaignExtraBulletVisual*);
#endif

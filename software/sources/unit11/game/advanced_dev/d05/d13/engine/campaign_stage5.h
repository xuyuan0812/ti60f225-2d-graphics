#ifndef CAMPAIGN_STAGE5_H
#define CAMPAIGN_STAGE5_H
#include <stddef.h>
#include "playable.h"
#include "../d31/stage5_host.h"
#include "../d31/message5.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignStage5 CampaignStage5;
size_t campaign_stage5_memory_bytes(void);
size_t campaign_stage5_heap_bytes(void);
int campaign_stage5_begin(Game *,size_t total_memory_budget);
void campaign_stage5_destroy(Game *);
void campaign_stage5_step(Game *,Input);
int campaign_stage5_spell_active(const Game *);
int campaign_stage5_shots_ready(const Game *);
int campaign_stage5_time_stop(const Game *);
void campaign_stage5_invalidate_capture(Game *);
void campaign_stage5_force_dissolve(Game *,int finished);
int campaign_stage5_boss_present(const Game *);
OtEnemy campaign_stage5_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {unsigned actor,generation,opcode,argc;float args[14];rb_vec origin;} CampaignStage5Presentation;
typedef struct {int script,bank;float width,height;} CampaignStage5Geometry;
typedef struct {CampaignStage5Presentation presentation[1024];unsigned presentation_count;rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;r5p_ex_effect effects[64],last_effect;unsigned effect_count;unsigned shake_remaining;int screen_effect_counter;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events,phase_events,phase_mask;int phase;uint32_t background_tint;int last_message_opcode,last_message_value;} CampaignStage5Visual;
int campaign_stage5_geometry(const Game *,unsigned slot,CampaignStage5Geometry *);
const CampaignStage5Visual *campaign_stage5_visual(const Game *);
const r5p_state *campaign_stage5_program(const Game *);
const r5h_state *campaign_stage5_timeline(const Game *);
const r5m_state *campaign_stage5_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_stage5_host_wired(void);
rb_pool *campaign_stage5_pool(const Game *);
unsigned campaign_stage5_active_transforms(const Game *);
rb_status campaign_stage5_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_stage5_clear(Game *,int,int);
void campaign_core_setup_pool(Game *,rb_pool *);
int campaign_core_collision(Game *,unsigned,rb_bullet *,unsigned,int,float,float);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
typedef struct {int phase,additive,collision_disabled,sprite_offset,alpha,alpha_timer;float width,height;} CampaignStage5BulletVisual;
int campaign_stage5_bullet_visual(const Game*,unsigned,CampaignStage5BulletVisual*);
#endif

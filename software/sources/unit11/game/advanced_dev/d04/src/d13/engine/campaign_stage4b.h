#ifndef CAMPAIGN_STAGE4B_H
#define CAMPAIGN_STAGE4B_H
#include <stddef.h>
#include "playable.h"
#include "campaign_pulse.h"
#include "../d30/stage4b_host.h"
#include "../d30/message4b.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignStage4B CampaignStage4B;
size_t campaign_stage4b_memory_bytes(void);
size_t campaign_stage4b_heap_bytes(void);
int campaign_stage4b_begin(Game *,size_t total_memory_budget);
void campaign_stage4b_destroy(Game *);
void campaign_stage4b_step(Game *,Input);
int campaign_stage4b_spell_active(const Game *);
int campaign_stage4b_shots_ready(const Game *);
int campaign_stage4b_time_stop(const Game *);
void campaign_stage4b_invalidate_capture(Game *);
void campaign_stage4b_force_dissolve(Game *,int finished);
int campaign_stage4b_boss_present(const Game *);
OtEnemy campaign_stage4b_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {unsigned actor,generation,opcode,argc;float args[14];rb_vec origin;} CampaignStage4BPresentation;
typedef struct {int script,bank;float width,height;} CampaignStage4BGeometry;
typedef struct {CampaignStage4BPresentation presentation[1024];unsigned presentation_count;rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;r4b_ex_effect effects[64],last_effect;unsigned effect_count;unsigned shake_remaining;int screen_effect_counter;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;int pulse_alpha,pulse_duration,pulse_repeats;uint32_t pulse_color;unsigned pulse_count;CampaignPulse pulse_layers[32];} CampaignStage4BVisual;
int campaign_stage4b_geometry(const Game *,unsigned slot,CampaignStage4BGeometry *);
const CampaignStage4BVisual *campaign_stage4b_visual(const Game *);
const r4b_state *campaign_stage4b_program(const Game *);
const r4h_state *campaign_stage4b_timeline(const Game *);
const r4m_state *campaign_stage4b_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_stage4b_host_wired(void);
rb_pool *campaign_stage4b_pool(const Game *);
unsigned campaign_stage4b_active_transforms(const Game *);
rb_status campaign_stage4b_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_stage4b_clear(Game *,int,int);
void campaign_core_setup_pool(Game *,rb_pool *);
int campaign_core_collision(Game *,unsigned,rb_bullet *,unsigned,int,float,float);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
#endif

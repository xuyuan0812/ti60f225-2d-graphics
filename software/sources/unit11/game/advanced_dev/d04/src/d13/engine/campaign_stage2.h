#ifndef CAMPAIGN_STAGE2_H
#define CAMPAIGN_STAGE2_H
#include <stddef.h>
#include "playable.h"
#include "campaign_pulse.h"
#include "../d28/stage2_host.h"
#include "../d28/message2.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignStage2 CampaignStage2;
size_t campaign_stage2_memory_bytes(void);
size_t campaign_stage2_heap_bytes(void);
int campaign_stage2_begin(Game *,size_t total_memory_budget);
void campaign_stage2_destroy(Game *);
void campaign_stage2_step(Game *,Input);
int campaign_stage2_spell_active(const Game *);
int campaign_stage2_shots_ready(const Game *);
int campaign_stage2_time_stop(const Game *);
void campaign_stage2_invalidate_capture(Game *);
void campaign_stage2_force_dissolve(Game *,int finished);
int campaign_stage2_boss_present(const Game *);
OtEnemy campaign_stage2_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;int pulse_alpha,pulse_duration,pulse_repeats;uint32_t pulse_color;unsigned pulse_count;CampaignPulse pulse_layers[32];} CampaignStage2Visual;
const CampaignStage2Visual *campaign_stage2_visual(const Game *);
const rsp_state *campaign_stage2_program(const Game *);
const rsh_state *campaign_stage2_timeline(const Game *);
const rsm_state *campaign_stage2_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_stage2_host_wired(void);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
#endif

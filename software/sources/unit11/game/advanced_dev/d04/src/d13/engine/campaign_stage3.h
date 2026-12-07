#ifndef CAMPAIGN_STAGE3_H
#define CAMPAIGN_STAGE3_H
#include <stddef.h>
#include "playable.h"
#include "../d29/stage3_host.h"
#include "../d29/message3.h"
/* One active heap allocation, owned by Game. Budget covers Game + active heap,
   not just sizeof(pointer). No other stage allocates a duplicate VM here. */
typedef struct CampaignStage3 CampaignStage3;
size_t campaign_stage3_memory_bytes(void);
size_t campaign_stage3_heap_bytes(void);
int campaign_stage3_begin(Game *,size_t total_memory_budget);
void campaign_stage3_destroy(Game *);
void campaign_stage3_step(Game *,Input);
int campaign_stage3_spell_active(const Game *);
int campaign_stage3_shots_ready(const Game *);
int campaign_stage3_time_stop(const Game *);
void campaign_stage3_invalidate_capture(Game *);
void campaign_stage3_force_dissolve(Game *,int finished);
int campaign_stage3_boss_present(const Game *);
OtEnemy campaign_stage3_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;} CampaignStage3Visual;
const CampaignStage3Visual *campaign_stage3_visual(const Game *);
const r3p_state *campaign_stage3_program(const Game *);
/* Ascending currently active native slots; limit R3P_ACTORS means end. */
unsigned campaign_stage3_actor_next(const Game *,unsigned first);
const r3h_state *campaign_stage3_timeline(const Game *);
const r3m_state *campaign_stage3_message(const Game *);
/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_stage3_host_wired(void);
rb_pool *campaign_stage3_pool(const Game *);
unsigned campaign_stage3_active_transforms(const Game *);
int campaign_stage3_error(const Game *);
rb_status campaign_stage3_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_stage3_clear(Game *,int,int);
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

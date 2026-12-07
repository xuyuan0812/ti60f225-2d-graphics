#ifndef CAMPAIGN_LASTWORD_H
#define CAMPAIGN_LASTWORD_H
#include <stddef.h>
#include "playable.h"
#include "../d21/lastword_timeline.h"

/* Game owns the decoded block and its VM state.
   The compact profile allocates an additional decoded block.
   Budgeting covers two blocks and the retry-record snapshot.
   Both storage layouts share the per-Game VM instance. */
typedef struct CampaignLastword CampaignLastword;
size_t campaign_lastword_memory_bytes(void);
size_t campaign_lastword_heap_bytes(void);
int campaign_lastword_begin(Game *,size_t total_memory_budget,int current_spell,int direct_showcase);
/* Partial original ordinary practice: shot0, Normal, source IDs3/7/10 only.
 * Shared lastword_stage allocation is an internal generic practice host owner,
 * not an assertion that these source cards are Last Words. */
int campaign_spell_practice_menu_unlocked(const cp_records*);
int campaign_spell_practice_available(const cp_records*,int source_id);
int campaign_spell_practice_begin(Game*,size_t total_memory_budget,int source_id);
void campaign_lastword_destroy(Game *);
void campaign_lastword_step(Game *,Input);
int campaign_lastword_spell_active(const Game *);
int campaign_lastword_shots_ready(const Game *);
int campaign_lastword_time_stop(const Game *);
void campaign_lastword_invalidate_capture(Game *);
void campaign_lastword_force_dissolve(Game *,int finished);
int campaign_lastword_boss_present(const Game *);
OtEnemy campaign_lastword_target(const Game *,unsigned identity);
/* Explicit renderer state: source values, not a substitute for visual output. */
typedef struct {unsigned actor,generation,opcode,argc;float args[14];rb_vec origin;} CampaignLastwordPresentation;
typedef struct {int script,bank;float width,height;} CampaignLastwordGeometry;
typedef struct {CampaignLastwordPresentation presentation[1024];unsigned presentation_count;rl_rect laser_probes[RL_CAPACITY*3];unsigned laser_probe_count,laser_hits,laser_grazes;rwp_event effects[64],last_effect;unsigned effect_count;unsigned shake_remaining;int screen_effect_counter;int darkness_alpha;float darkness_radius;unsigned pulse_remaining,visual_events,message_events;int last_message_opcode,last_message_value;uint32_t background_tint;int result_power,result_orbs;unsigned result_points,result_graze;int64_t result_bonus;int last_control_kind,last_phase_outcome,last_phase_sub;unsigned last_phase_tick,control_counts[9];int pulse_alpha,next_supervisor,retry_menu,warp_barrier_stopped;float shake_x,shake_y;} CampaignLastwordVisual;
int campaign_lastword_geometry(const Game *,unsigned slot,CampaignLastwordGeometry *);
const CampaignLastwordVisual *campaign_lastword_visual(const Game *);
const rwp_state *campaign_lastword_program(const Game *);
const rwh_state *campaign_lastword_timeline(const Game *);

/* Component readiness remains separate from EXE/board/renderer equivalence. */
int campaign_lastword_host_wired(void);
rb_pool *campaign_lastword_pool(const Game *);
const rwbt_pool *campaign_lastword_bullet_pool(const Game *);
unsigned campaign_lastword_active_transforms(const Game *);
rb_status campaign_lastword_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_lastword_clear(Game *,int,int);
void campaign_core_setup_pool(Game *,rb_pool *);
int campaign_core_collision(Game *,unsigned,rb_bullet *,unsigned,int,float,float);
int campaign_core_collision_at_age(Game *,unsigned,rb_bullet *,unsigned,int,float,float,unsigned);
/* Shared core hooks: implemented only by playable.c owner. */
void campaign_core_life(Game *);
void campaign_core_shots(Game *,Input);
rb_status campaign_core_emit(Game *,const rb_descriptor *,const rbt_program *,rb_vec);
unsigned campaign_core_clear(Game *,int mode,int despawn);
int campaign_core_bullet_visit(void *,unsigned);
void campaign_core_miss(Game *);
typedef struct {int phase,additive,collision_disabled,sprite_offset,alpha,alpha_timer;float width,height;} CampaignLastwordBulletVisual;
int campaign_lastword_bullet_visual(const Game*,unsigned,CampaignLastwordBulletVisual*);
void campaign_lastword_miss(Game*);
void campaign_lastword_life(Game*);
int campaign_lastword_retry(Game*,size_t);
void campaign_lastword_history(const Game*,unsigned*,unsigned*,int*);
typedef struct {int flags,count,stride;const rb_vec *positions;} CampaignLastwordTrail;
int campaign_lastword_trail(const Game*,unsigned,CampaignLastwordTrail*);
#endif

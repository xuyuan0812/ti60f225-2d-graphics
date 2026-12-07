#include "../d14/challenge_progress.h"
#ifndef PLAYABLE_H
#define PLAYABLE_H
#include <stdio.h>
#include "../d24/rank.h"
#include "../d18/final_route.h"
#include "items.h"
#include "reward_clock.h"
#include "message.h"
#include "../d15/accounting.h"
#include "../d22/midboss.h"
#include "../d27/endboss.h"
#include "../d12/bullet_transforms.h"
#include "../d11/original_rng.h"
#include "../d23/option_targeting.h"
#include "../d25/road.h"
#include "../d32/runtime.h"
#include "../d10/bullet_patterns.h"
#include "../d08/boundary_damage.h"
typedef struct { int dx,dy,fire,focus,advance,bomb; } Input;
#define FEEDBACK_CAPACITY 2048
#define FEEDBACK_ACTORS 512
typedef struct {unsigned id,spawn_tick,flash_tick,seen_tick;int stage,valid,flash_valid,aligned,boss,flash_timer,flash_block;float x,y;} FeedbackActor;
typedef struct {unsigned event_id,tick,target_id,target_slot,target_spawn_tick,shot_slot,shot_birth_tick,shot_generation;int kind,stage,boss,youkai_aligned,animation,source_option,shot_type,aggregate,hp_delta,nominal_loss,flash,damage_feedback_level,death_mode,true_killed,phase_ended,suppress_death_effects;float x,y,shot_x,shot_y,vx,vy;} FeedbackEvent;
typedef struct {float effect_dt;FeedbackEvent events[FEEDBACK_CAPACITY];FeedbackActor actors[FEEDBACK_ACTORS];unsigned count,overflow_total,sequence,target_slot,shot_generation[128];unsigned flash_pending[(FEEDBACK_ACTORS+31)/32];} Feedback;
typedef struct {unsigned tick,kind,entity,count; float x,y;} SourceEvent;
enum {SE_TIMEOUT_REMOVE_BULLETS_4=1,SE_DEATH_DESPAWN_BULLETS_8000,SE_PHASE_NONBOSS_DEATH,SE_DROP_ITEMS_PENDING,SE_BOSS_UNREGISTER,SE_PRESENTATION,SE_LIFE_CALLBACK,SE_SPELL_START,SE_SPELL_END,SE_DIALOGUE_SKIP,SE_LASTSPELL_UNKNOWN,SE_SPELL_REWARD_PENDING,SE_DIALOGUE_CLEAR,SE_AUTOCOLLECT_PENDING,SE_SCRIPT_ACTOR_DEATH};
typedef struct {
 Feedback feedback;
 struct CampaignStage2 *stage2;
 struct CampaignStage3 *stage3;
 struct CampaignStage4B *stage4b;
 struct CampaignStage5 *stage5;
 r6_route_profile route_profile;r6_route_choice route_choice;
 cp_records challenge_records;cp_run challenge_run;uint64_t challenge_token;
 struct CampaignFinal *final_stage;struct CampaignExtra *extra_stage;struct CampaignLastword *lastword_stage;
 struct CampaignBombs *bombs;
 RrRank rank_state;int enemy_manager_timer,enemy_manager_previous;float enemy_manager_fraction;
 float frame_scale,player_timer_fraction,shot_timer_fraction,gauge_ramp_fraction,gauge_delay_fraction,special_bomb_fraction;
 int player_timer_previous,shot_timer_previous,source_death_pending,bomb_spell_damage_enabled;
 float shot_age_fraction[128];int shot_age_previous[128];
 int initial_life_count,stage_result_credited,result_pending,result_stage,result_orbs,result_power;
 unsigned result_graze,result_points;int64_t result_bonus;
 int damage_bomb_hit[RR_CAPACITY];unsigned damage_bomb_tick[RR_CAPACITY];
 OtState option;
 RiState items; RiSpellClock spell_clock; RcaGauge gauge; RcaCancelPool cancels; CampaignMessage ending; rbc_exit exit;
 int special_bomb,special_bomb_timer,item_time_orb_mode,deathbomb_freeze;
 int bullet_suppression;
 int player_state,player_timer,death_window,player_cancel_cooldown;
 int last_phase_kind,last_phase_stage,last_phase_sub;unsigned last_phase_entity,last_phase_tick,phase_sequence;
 int stage,source_stage_index,clock_time,lastspell_state,ending_started,stage_cleared;
 int item_drop[RR_CAPACITY],hit_accumulator[RR_CAPACITY],boss_drop_power,boss_drop_point;
 int shot_extreme[128]; unsigned char bullet_grazed[RB_CAPACITY]; unsigned bullet_identity[RB_CAPACITY];
 unsigned reward_effect_timer,homing_updates,bullet_despawn_calls[RB_CAPACITY];
 int spawn_cancel_latched[RB_CAPACITY],spawn_cancel_pending[RB_CAPACITY],spawn_cancel_type[RB_CAPACITY],spawn_cancel_count[RB_CAPACITY],shared_cancel_type;
 rr_world road; rbt2_pool bullets; rmp_state midboss; rep_state endboss; rbt_rng source_rng;
 unsigned boss_kind, end_familiar_ids[64], end_familiar_generations[64], endboss_kills, endboss_timeouts, endboss_life_transitions, endboss_unregisters;
 unsigned dialogue_started, dialogue_finished, dialogue_skip_adapter, advance_pressed, previous_advance;
 unsigned boss_id,boss_schedule_id,familiar_ids[8],midboss_kills,midboss_timeouts,midboss_unregisters;
 unsigned presentation_events,pending_reward_events,cleared_bullets,phase_removed_enemies;
 SourceEvent source_events[512]; unsigned source_event_count,script_clear_kills;
 unsigned boss_spawn_tick,boss_end_tick,scan_slot; int pending_parent_damage;
 rs_state schedule;
 BdShot shots[BD_POOL_CAPACITY]; float shot_x[128],shot_y[128],shot_vx[128],shot_vy[128]; unsigned hit_age[128];
 unsigned shot_birth_tick[128],shot_age[128]; float shot_speed[128];
 float homing_x,homing_y; int homing_boss_valid,power;
 unsigned phase_death[RR_CAPACITY];
 unsigned actor_id[RR_CAPACITY],last_age[RR_CAPACITY]; int shield[RR_CAPACITY]; rb_shooter shooter[RR_CAPACITY];
 unsigned tick,status,rng,kills,damage,misses,withdrawals,shot_count,shield_hits,hit_contacts;
 float x,y,option_x,option_y,option_vx,option_vy; int lives,focus,invuln,death_timer,shot_timer,youkai,focus_frames;
 float last_kill_x,last_kill_y; unsigned last_kill_tick;
 unsigned free_access; /* Menu admission only; never fabricates records. */
 int stress_immunity;
 int stress_no_player; /* Empty stress world: no pilot, shots or player contacts. */
} Game;
void game_init(Game *g);
int campaign_core_stage_admit(const Game*,int previous,int next);
int campaign_main_stage_begin(Game*,size_t,int stage,int final_route);
void game_step(Game *g,Input in);
Input game_autopilot(const Game *g);
void game_dump(FILE *f,const Game *g,Input in);
/* Caller owns backend-specific cull/release. Return -1 error,0 retain,1 release. */
int campaign_core_collision(Game*,unsigned,rb_bullet*,unsigned,int,float,float);
int campaign_core_collision_at_age(Game*,unsigned,rb_bullet*,unsigned,int,float,float,unsigned);
int campaign_core_external_collision(Game*,rb_bullet*,unsigned char*,unsigned*,int,float,float,unsigned);
void campaign_core_setup_pool(Game*,rb_pool*);
void campaign_core_rank_event(Game*,int);
void campaign_core_enemy_begin(Game*,int);
void campaign_core_enemy_end(Game*);
void campaign_core_stage_rank_reset(Game*);
void campaign_core_result_start(Game*);
void campaign_core_result_update(Game*);
void campaign_core_player_timer_set(Game*,int);
int campaign_core_damage_ticked(const Game*);
void campaign_core_bomb_shake(Game*,int);
void campaign_core_bomb_player(Game*,Input*,int);
void campaign_core_bomb_effects(Game*);
int campaign_core_bomb_active(const Game*);
void campaign_core_bomb_spell_start(Game*);
int campaign_core_bomb_damage(Game*,float,float,float,float,int,int*);
int campaign_core_bomb_damage_enabled(const Game*);
void campaign_core_shot_contact(Game*,unsigned,float);
size_t campaign_core_aux_memory_bytes(void);
void game_destroy(Game*);
int game_player_collision_shape(const Game *,RcaPlayer *);
#endif

void campaign_core_phase_outcome(Game*,const rbc_event*);

void campaign_core_spell_history_begin(Game*,int);
void campaign_core_spell_history_end(Game*,int);

/* Presentation-only observation; never changes battle state or consumes RNG. */
void campaign_feedback_begin(Game*);
void campaign_feedback_target(Game*,unsigned,unsigned,float,float,int,int);
void campaign_feedback_damage(Game*,int,int,int,int,const int*,unsigned);
void campaign_feedback_death(Game*,unsigned,unsigned,float,float,int,int,int,int);
void campaign_feedback_dump(FILE*,const Game*);

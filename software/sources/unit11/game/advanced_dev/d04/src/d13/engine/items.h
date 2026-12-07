#ifndef REFERENCE_ITEMS_H
#define REFERENCE_ITEMS_H
#include <stdint.h>
/* Pinned source projection, source logical 60 Hz ticks, not EXE calibrated. */
#define RI_CAPACITY 2096
#define RI_COMPLETE_ALL 0x1ffu
enum { RI_C_GAUGE=1u, RI_C_DAMAGE=2u, RI_C_GRAZE=4u, RI_C_KILL=8u,
 RI_C_FAMILIAR=16u, RI_C_CANCEL=32u, RI_C_DEATH=64u, RI_C_SPELL=128u,
 RI_C_ITEM_PARAMS=256u };
enum { RI_CANCEL_INERT=-1,RI_POWER_SMALL,RI_POINT,RI_POWER_BIG,RI_BOMB,RI_POWER_FULL,RI_EXTEND,
 RI_POINT_STAR,RI_TIME,RI_POINT_SMALL,RI_RESERVED9,RI_TIME_APEX };
enum { RI_DEFAULT,RI_AUTOCOLLECT,RI_DEATH_SPREAD,RI_TIME_RISING,
 RI_RESERVED4,RI_TIME_RISING_APEX };
typedef struct { float auto_speed,collection_box,value_line,movement_normal,movement_focus; } RiParams;
typedef struct {
 float x,y; int focus,shot_timer,dying,spawning,spell_active,extreme_human;
 int item_time_orb_mode,shot_type; unsigned graze;
} RiPlayer;
typedef struct {
 float x,y,vx,vy;
 unsigned timer; float timer_fraction; int next; unsigned char active; int8_t type; unsigned char state,max_value;
} RiItem;
typedef struct { float start_x,start_y,target_x,target_y; int prev; } RiItemCold;
typedef struct {
 RiItem item[RI_CAPACITY]; RiItemCold item_cold[RI_CAPACITY]; RiParams params;
 int head,tail; unsigned next_index,count,spawned,collected,lost,clipped;
 int power,lives,bombs,difficulty; int64_t score;
 unsigned point_items,stage_point_items,point_extends,point_value;
 int booked_orbs,total_orbs,pending_orbs; unsigned completeness;
 unsigned drop_counter,drop_schedule_index,powerups,clear_bullet_requests;
 int subrank_delta,gauge_delta,gauge_suppression_timer; float gauge_suppression_fraction;
 unsigned collected_by_type[11],reward_timer; float reward_x,reward_y;
 unsigned spell_bonus_counter,spell_bonus_limit,spell_bonus_award,spell_bonus_pending,run_captures;int spell_bonus_disabled;
 unsigned reward_active,spell_bonus_progress; /* AddBonusProgress requested delta; host owns cap/gates. */
 /* Required when a collection triggers a clear; called synchronously with context.
    May append items via ri_spawn, but must not recursively step/delete existing items.
    Return zero on failure. Missing/failed callbacks set error; requests is audit-only. */
 int (*clear_bullets)(void*);
 void (*rank_delta)(void*,int);
 int (*random)(void*,float*); void *context; int error;
} RiState;
/* Caller must supply verified SHT header fields. Invalid params fail closed. */
RiParams ri_boundary_params(void);
/* Optional native libm qualification before opening the Game clock. */
int ri_sincos_qualify(void);
int ri_init(RiState*,const RiParams*,int difficulty,int initial_power);
/* Explicit single-foreground-owner index and field-orb count. The owner's
 * active items and linked list must agree; raw array/list/type replacement
 * must re-enable it. Generic caller states retain the complete scans. */
void ri_index_enable(RiState *);
void ri_index_forget(RiState *);
unsigned ri_index_next(const RiState *,unsigned);
/* Read candidate bits for a read-only capture; validate item.active while
 * consuming them, as ri_index_next does. No simulation may run mid-capture. */
uint32_t ri_index_word(const RiState *,unsigned word);
int ri_spawn(RiState*,int type,int state,float x,float y,const RiPlayer*);
void ri_step(RiState*,const RiPlayer*);
void ri_step_dt(RiState*,const RiPlayer*,float dt);
void ri_set_gauge_suppression(RiState*,int);
void ri_autocollect(RiState*);
void ri_cancel_autocollect(RiState*);
int ri_power_level(int power);
unsigned ri_field_orbs(const RiState*);
int ri_last_spell_threshold(int stage_index,int difficulty);
/* -1 unknown/incomplete; otherwise original ECL operand value 0 or 2. */
int ri_last_spell_state(const RiState*,int stage_index,int difficulty);
void ri_book_orbs(RiState*,int amount);
/* Same ordering/random draws as Enemy::DropItems: base item, power group, points. */
int ri_drop_enemy(RiState*,int drop_type,int power_count,int point_count,
                 int bomb_hit,float x,float y,const RiPlayer*);
/* ECL opcode 142 differs: first item is BIG power. Opcode168 uses point_only=1. */
int ri_script_drop(RiState*,int count,int point_only,float x,float y,const RiPlayer*);
/* Exact stage1 ECL opcode144 counts; unrecognized sub leaves caller state intact. */
int ri_stage1_drop_counts(unsigned sub,int *power_count,int *point_count);
int ri_capture_orbs(int time_limit,int time_remaining,int timeout_spell);
int ri_capture_reward(RiState*,int time_limit,int time_remaining,int timeout_spell,
                      float tracked_effect_x,float tracked_effect_y);
/* Host supplies actual reward-effect timer; no invented ANM timing. */
void ri_reward_tick(RiState*,unsigned effect_timer,const RiPlayer*);
void ri_reward_tick_fraction(RiState*,unsigned,float,const RiPlayer*);
void ri_flush_reward_on_spell_start(RiState*);
/* Call at source death-window tick and death commit, not immediately on collision. */
void ri_death_window_tick(RiState*);
void ri_death_commit(RiState*,float x,float y,const RiPlayer*);
void ri_bonus_add(RiState*,unsigned);
void ri_bonus_award_flush(RiState*);
#endif

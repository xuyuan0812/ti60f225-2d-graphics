#ifndef REFERENCE_LASER_H
#define REFERENCE_LASER_H
#include <stdint.h>
#define RL_CAPACITY 256
#define RL_SLOTS 32
/* Unit-rate ticks. Original-coordinate floats, never display pixels. */
typedef struct { float x,y; } rl_vec;
typedef struct {
 rl_vec origin; float angle,speed,start,end,length,width;
 int32_t startup,duration,shrink,hit_start,hit_end;
 uint16_t flags,color,type; int aimed;
} rl_desc;
typedef enum {RL_STARTING,RL_ACTIVE,RL_SHRINKING} rl_state;
typedef struct {
 rl_desc d; float current_width,draw_width; int timer,in_use;
 rl_state state; unsigned hide_cap,alpha;
} rl_laser;
typedef struct {rl_laser laser[RL_CAPACITY]; int suppression;} rl_pool;
typedef struct {int selected,slot[RL_SLOTS];} rl_slots;
typedef struct {rl_vec center,size,origin;float angle;int graze;} rl_rect;
typedef void (*rl_probe_fn)(void*,const rl_rect*);
typedef void (*rl_item_fn)(void*,rl_vec);
typedef enum {RL_OK,RL_SUPPRESSED,RL_FULL,RL_INVALID} rl_result;
typedef enum {RL_PLAYER_ALIVE,RL_PLAYER_DYING,RL_PLAYER_SPAWNING,RL_PLAYER_OTHER} rl_player_state;
typedef struct {rl_vec pos,half;rl_player_state state;} rl_player;
typedef struct {int hit,replay_hit,graze;} rl_contact;
/* Optional sole-foreground native pool optimization. Pool layout is unchanged.
 * After enabling, every activation must use rl_spawn/create; raw deactivation
 * remains allowed. Call forget before object lifetime ends. Failure to reserve
 * an index only falls back to the original complete scan. */
int rl_index_enable(rl_pool*);
void rl_index_forget(rl_pool*);
/* Borrowed live upper bound, refreshed after callback spawns. Do not write it;
 * a generic unregistered pool always returns RL_CAPACITY. */
const unsigned *rl_scan_begin(rl_pool*);
void rl_init(rl_pool*);
void rl_slots_init(rl_slots*);
rl_result rl_spawn(rl_pool*,const rl_desc*,rl_vec player,int *index);
rl_result rl_create(rl_pool*,rl_slots*,const rl_desc*,rl_vec player);
/* Tick emits ordered collision calls, including fall-through duplicate calls.
   A callback must update player state after a lethal hit before the next call. */
void rl_tick(rl_pool*,rl_probe_fn,void*);
rl_contact rl_collide(const rl_rect*,const rl_player*);
void rl_cancel(rl_laser*);
/* CancelBullets laser half: mode4 also clears flag4 and produces no items. */
void rl_clear(rl_pool*,int mode,int award_items,rl_item_fn,void*);
/* DespawnBullets laser half: includes flag4; optional extra origin item. */
void rl_despawn(rl_pool*,int award_items,rl_item_fn,void*);
/* Resolved operands only; 119 includes enemy world offset, 154 clears aliases only.
   Returns -1 invalid, 0 success, 1 for opcode120 active, 0 for inactive. */
int rl_command(rl_pool*,rl_slots*,int opcode,int slot,float a,float b,rl_vec world,rl_vec player);
void rl_ex_rotating(int variant,rl_vec origin,float angle,int periodic12,rl_probe_fn,void*);
void rl_endpoints(const rl_laser*,rl_vec*,rl_vec*);
#endif

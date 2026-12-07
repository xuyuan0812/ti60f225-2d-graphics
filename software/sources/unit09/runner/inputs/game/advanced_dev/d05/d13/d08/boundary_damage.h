#ifndef BOUNDARY_DAMAGE_H
#define BOUNDARY_DAMAGE_H
#include <stddef.h>
#include <stdint.h>
/* Static-reference subset, integer logical ticks, not runtime calibrated. */
enum { BD_INITIAL_POWER=0, BD_POOL_CAPACITY=128 };
typedef struct {
 int interval,phase,damage,source_option,shot_type,spawn_callback,update_callback;
 float x,y,width,height,angle,speed;
} BdShotSpec;
typedef struct { int upper_exclusive,count; const BdShotSpec *specs; } BdLevel;
typedef struct { const BdShotSpec *spec; int state; } BdShot;
const BdLevel *bd_level(int focused,int power);
/* timer is original 20-tick burst phase, NOT total game time. Caller supplies
   validated input/state/HasTicked gates and selected focus on this tick. */
size_t bd_spawn(BdShot pool[BD_POOL_CAPACITY],int focused,int power,int timer);
/* Caller has established AABB overlap. Boundary specs are types 0/1 only.
   Marks shot HIT immediately, thus subsequent enemies cannot take this hit. */
int bd_contact(BdShot *shot,int bombing);
int bd_gauge_damage(int raw,int extremely_youkai);
/* Input has already undergone collision/regions/gauge/secondary-box sum.
   acceptsDamage gates COLLISION externally, damageable gates HP here. */
int bd_enemy_hp_loss(int aggregate,int damageable,int spell_active,int bomb_hit,
 int bomb_damage_enabled,int attached,int reduction_timer,int boss);
/* Parent damage is based on already-applied child damage, not raw shot. */
int bd_parent_hp_loss(int child_loss,int bombing,int reduction_timer,int boss,
 int parent_hp,int highest_callback_threshold);
#endif

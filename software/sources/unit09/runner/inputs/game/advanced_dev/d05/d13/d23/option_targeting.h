#ifndef REFERENCE_OPTION_TARGETING_H
#define REFERENCE_OPTION_TARGETING_H
#include <stdint.h>
typedef struct {float x,y;} OtVec;
enum {OT_INACTIVE,OT_INITIALIZING,OT_ACTIVE,OT_EXITING};
enum {OT_FOLLOWING,OT_LEFT,OT_RIGHT,OT_TRACKING};
typedef struct {
 uint32_t id; OtVec position,world; int active,attached;
 /* Explicit source predicates. Unknown eligibility is 0 (fail closed). */
 int eligibility_known,no_sprite,hide_primary,youkai_aligned,no_damage_during_stop,accepts_damage;
} OtEnemy;
typedef struct {
 int lifecycle,behavior,timer,focus,focus_frames,youkai,callback;
 uint32_t target; OtVec position,velocity;
 unsigned acquisitions,clears,unknown_candidates;
 float timer_fraction;int timer_previous;
} OtState;
void ot_init(OtState *);
void ot_focus(OtState *,int focus);
void ot_remove(OtState *,uint32_t id);
/* Invoke in original ascending enemy slot order. retained is the CURRENT
   retained target view, before this candidate's comparison. */
void ot_candidate(OtState *,const OtEnemy *candidate,const OtEnemy *retained,float player_x,int bomb);
/* Player option callback precedes StartShooting/UpdateShooting; timer increments
   AFTER callback. Missing/inactive target is cleared, never replaced by nearest. */
void ot_update(OtState *,OtVec player,int shot_timer,int fire,const OtEnemy *target);
/* Spawn callback1 only. Callback0 update means no in-flight steering. */
void ot_update_dt(OtState*,OtVec,int,int,const OtEnemy*,float);
void ot_birth(const OtState *,const OtEnemy *,OtVec origin,float angle,float speed,OtVec *velocity,float *actual_angle);
#endif

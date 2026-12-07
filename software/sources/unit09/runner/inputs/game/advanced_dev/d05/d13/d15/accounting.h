#ifndef REFERENCE_COLLISION_ACCOUNTING_V1_H
#define REFERENCE_COLLISION_ACCOUNTING_V1_H
#include <stdint.h>
#include <stddef.h>
/* Source coordinate units, full widths unless explicitly half. */
typedef struct { float x,y; } RcaVec;
typedef struct {
 int shot_type,gauge,human_limit,youkai_limit,human_extreme,youkai_extreme,human_tint,youkai_tint;
 int ramp,delay,bomb;
 uint32_t graze_stage,graze_total;
} RcaGauge;
typedef struct { int graze_delta,score,apex_requests; } RcaGrazeReward;
typedef struct { RcaVec position; float hurt_half,graze_half; int state; } RcaPlayer;
/* Shared read-only validity/state predicates used by collision and diagnostics. */
int rca_player_valid(const RcaPlayer *);
int rca_player_contact_can_kill(const RcaPlayer *);
typedef struct { RcaVec position; float full_x,full_y; int age,disabled,cancel_immune,grazed; } RcaBullet;
typedef struct { int active,item_type; RcaVec center,size; float radius,angle; unsigned hits; int lifetime; float radius_growth; RcaVec size_growth; } RcaCancel;
typedef struct { int valid,graze,hit,die,despawn,cancel_type,cancel_count; } RcaCollision;
/* Invalid type returns 0 without changing output. All 21 source templates. */
int rca_bullet_size(int type,float *full_size);
/* Unpaused unit ANM clock, template time0 already executed. 0 invalid. */
unsigned rca_despawn_calls(int type,int color);
/* prior_calls excludes current call; -1 unsupported/invalid, 0 continue,1 release. */
int rca_despawn_done(int type,int color,unsigned prior_calls,int paused,int interrupt);
int rca_gauge_init(RcaGauge *,int shot_type);
void rca_gauge_add(RcaGauge *,int delta,int force);
int rca_extreme_human(const RcaGauge *);
int rca_extreme_youkai(const RcaGauge *);
/* Host supplies source focusTransitionFrames, shotTimer and focusMode, not key aliases. */
int rca_gauge_tick(RcaGauge *,int dialogue,int transition_frames,int shot_timer,int focus,float multiplier);
RcaGrazeReward rca_award_graze(RcaGauge *,int is_youkai,int has_boss,int spell_active,int suppress_extra);
/* Only active moving bullets; host owns spawn gating and release. Cancels inspect bullet CENTER,
   strict circle edge, inclusive rectangle edges; first matching region wins. */
RcaCollision rca_bullet_step(RcaBullet *,const RcaPlayer *,RcaCancel *,size_t);
/* Call for EACH accepted shot collision BEFORE adding total direct-shot damage. Consumes
   accumulator even when no orb emitted; output TIME/state TIME_RISING at shot position. */
int rca_damage_drain(const RcaGauge *,int *accumulator,int descriptor_extreme_behavior);
int rca_damage_end(int *accumulator,int total_direct_shot_damage);
int rca_death_orbs(const RcaGauge *,int suppress_death_effects);
/* Exact chain counts, NOT an implementation of attachment lifetime or random scatter. */
int rca_chain_child_orbs(int shot_type,int current_parent_count);
#define RCA_CANCEL_CAPACITY 192
typedef struct { RcaCancel region[RCA_CANCEL_CAPACITY]; } RcaCancelPool;
void rca_cancel_init(RcaCancelPool *);
/* Managed variant: activate only with circle/rect helpers. Call invalidate
 * after raw pool replacement or any geometry/activation change; hits and deactivations are safe. */
void rca_cancel_view_invalidate(void);
/* True certifies no active regions; native writers invalidate this view. */
int rca_cancel_empty_managed(const RcaCancelPool *);
RcaCollision rca_bullet_step_managed(RcaBullet *,const RcaPlayer *,RcaCancelPool *);
RcaCollision rca_spawn_cancel_managed(RcaVec,int,int *,int *,int,RcaCancelPool *);
int rca_clear_cancel_managed(RcaCancelPool *,RcaVec,int,int *);
/* Returns inserted index, or -1 invalid. Saturation overwrites slot191. */
int rca_cancel_circle(RcaCancelPool *,RcaVec,float radius,float growth,int lifetime,int type);
int rca_cancel_rect(RcaCancelPool *,RcaVec center,RcaVec size,int type,int lifetime);
int rca_cancel_tick(RcaCancelPool *);
/* Return 1 matching region, 0 none, -1 invalid; exact type, NO type9 conversion.
   repeats=2 for RemoveAllBullets, =1 for DespawnBullets. */
int rca_clear_cancel(RcaCancelPool *,RcaVec,int repeats,int *shared_type);
/* Host passes source shared bulletCancelItemType and per-bullet cancelledDuringSpawn.
   Test after source spawning movement; finalize only when source spawn ANM ends.
   Source goto activateBullet then overwrites DESPAWNING with FIRED: this helper
   reports reward only, NOT despawn. Continue active movement/collision this tick. */
RcaCollision rca_spawn_cancel(RcaVec,int immune,int *latched,int *shared_type,int animation_finished,RcaCancelPool *);
/* Scatter callback MUST perform one item's source random position and SpawnItem
   interleaved in source order; a 0 return stops with failure, never implies zero orbs. */
typedef int (*RcaScatterEmit)(void *,RcaVec center,float radius_max,int item_state);
typedef int (*RcaDirectEmit)(void *,RcaVec position,int item_state);
typedef struct { int current_parent_count,shot_type,bomb,parent_is_boss; } RcaChain;
int rca_chain_child(RcaChain *,RcaVec,RcaCancelPool *,RcaScatterEmit,void *);
int rca_chain_parent(int linked_child_count,RcaVec,RcaCancelPool *,RcaScatterEmit,void *,int *suppression_timer);
int rca_chain_attached(RcaGauge *,RcaVec,RcaDirectEmit,void *,int *suppression_timer);
/* Completeness is host evidence, never inferred from a zero total. */
enum { RCA_COLLISION=1,RCA_GAUGE=2,RCA_GRAZE=4,RCA_DAMAGE=8,RCA_DEATH=16,
 RCA_CHAIN=32,RCA_CANCEL=64,RCA_ITEMS=128,RCA_CAPTURE=256,RCA_MISS=512,RCA_ALL=1023 };
int rca_complete(uint32_t implemented,uint32_t failed);
#endif

#ifndef TITLE_ACCOUNTING_H
#define TITLE_ACCOUNTING_H
#include "game_cadence.h"
/* Single foreground owner: exact cadence polling and one commit per UI step.
 * One initialization per owner lifetime; callbacks must not reenter. */
typedef enum { TA_NORMAL_STEP=1, TA_STEP_UNKNOWN=3 } TaStep;
typedef TaStep (*TaDeliver)(void *ctx);
/* Keep diagnostic values stable while removing storage-only states. */
typedef enum {
 TA_IDLE=0,TA_DELIVERED=1,TA_REFUSED_OWNER=7,TA_BUSY=8,TA_FROZEN=9,
 TA_BAD_ARGUMENT=10,TA_CLOCK_FAULT=13,TA_UNKNOWN_STEP=15,TA_CATCHING_UP=16
} TaResult;
typedef struct {
 GameCadence cadence;
 uint64_t epoch,total_delivered;
 unsigned initialized,in_callback,frozen;
 TaResult reason;
 uint64_t wall_steps_discarded;
} TitleAccounting;
typedef struct { unsigned delivered; } TaBatch;
TaResult ta_init(TitleAccounting *,uint64_t epoch,uint64_t now);
/* Poll once, dispatch each accepted UI step and commit it exactly once. */
TaResult ta_batch(TitleAccounting *,uint64_t now,TaDeliver,void *,TaBatch *);
/* At most one committed step; retain all remaining debt. */
TaResult ta_slice(TitleAccounting *,uint64_t now,TaDeliver,void *,TaBatch *);
/* Poll without dispatch or commit. Nonzero requires a later delivery. */
int ta_pending(TitleAccounting *,uint64_t now);
/* Legacy presentation policy: count excess demand explicitly, never skip an
 * already executed gameplay state. The active application uses slice/batch. */
TaResult ta_frame(TitleAccounting *,uint64_t now,TaDeliver,void *,TaBatch *);
#endif

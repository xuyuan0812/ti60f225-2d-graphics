#ifndef TARGET_GAME_ACCOUNTED_H
#define TARGET_GAME_ACCOUNTED_H
#include "title_accounting.h"
/* One foreground owner. Do not mix accounted dispatch with batch/frame
 * or an independent cadence commit. Stop invalidates the active owner. */
typedef int (*TargetTitleClock)(void *ctx,uint64_t *now);
typedef struct {
 TaResult accounting;unsigned delivered;
} TargetAccountedFrame;
TaResult target_game_accounted_open(uint64_t now);
uint64_t target_game_wall_steps_discarded(void);
/* Sole foreground observer; copies state without clock sampling or mutation.
 * out must be a live nonaliasing destination. */
void target_game_accounted_diagnostics(TitleAccounting *out);
TargetAccountedFrame target_game_accounted_frame(TargetTitleClock,void *);
/* Same foreground owner: poll the clock cheaply during GPU/flip waits.
 * Nonzero requires accounted_frame; only that entry dispatches/commits UI. */
int target_game_accounted_pending(uint64_t now);
/* Same foreground owner only. Read the debt accrued by the preceding pending
 * poll; no clock sample, input dispatch, commit or full-structure copy. */
uint32_t target_game_accounted_debt(void);
/* Recover a verified debt-overflow abort only AFTER physical GPU/flip and
 * software-queue quiescence. Disposes the old Game, preserves records/launch,
 * enters ERROR and starts a new owner clock. Never resumes the aborted Game. */
TaResult target_game_accounted_recover_error(TargetTitleClock,void *);
#endif

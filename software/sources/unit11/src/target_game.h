#ifndef TARGET_GAME_H
#define TARGET_GAME_H
#include "ui_shell.h"
#include "target_marker_clock.h"
#include "ui_game_adapter.h"
/* Called only by sole foreground owner. No ISR calls; no API mixing. */
int target_game_start(void);
/* Quiescent foreground boundary; wall-clock boot/idle/demo policy. */
int target_game_foreground(uint64_t now,unsigned key_activity);
extern volatile uint32_t target_attract_enabled,target_attract_active,target_attract_remaining;
extern volatile uint32_t target_stage_wait_active,target_stage_wait_remaining;
int campaign_finish_stage_wait(Game *);
void target_game_frame(void);
/* Sole foreground caller, 1..4 logical steps, one sample and edge delivery. */
void target_game_batch(unsigned steps);
void target_game_stop(void);
/* Read-only diagnostics/presenter boundary; never invoke backend from reader. */
const UiShell *target_game_shell(void);
const TargetMarkerClock *target_game_marker_clock(void);
unsigned target_game_marker_alpha8(const Game *);
const UiGameAdapter *target_game_adapter(void);
/* Validate the linker memory map before allocating Game.
 * The platform provider supplies the application and heap boundaries.
 * Game allocation uses the validated heap region. */
int target_game_memory_ready(void);
#endif

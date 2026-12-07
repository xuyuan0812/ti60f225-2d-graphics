#ifndef UI_SHELL_H
#define UI_SHELL_H
#include <stdint.h>
typedef enum { UI_UP=1, UI_DOWN=2, UI_LEFT=4, UI_RIGHT=8, UI_FIRE=16, UI_FOCUS=32, UI_BOMB=64, UI_PAUSE=128, UI_CONFIRM=256, UI_CANCEL=512, UI_ADVANCE=1024 } UiAction;
typedef enum { UI_TITLE, UI_MODE, UI_EXTRA, UI_LASTWORD, UI_HELP, UI_PLAYING, UI_PAUSED, UI_QUIT_CONFIRM, UI_RESULTS, UI_GAMEOVER, UI_ERROR, UI_SPELL_PRACTICE, UI_MAIN_STAGE, UI_DEMO_CENTER, UI_BASIC_DEMO, UI_BOSS_STRESS, UI_ADVANCED_DEMO, UI_ALPHA_SHOWCASE, UI_STRESS_PAUSED, UI_STATE_COUNT } UiState;
typedef enum { UI_DEMO_BASIC,UI_DEMO_BITBLT,UI_DEMO_ALPHA_COLORPLAY,UI_DEMO_ALPHA_SHOWCASE,UI_DEMO_MAIN1_STRESS,UI_DEMO_BOSS_STRESS,UI_DEMO_PURE_STRESS,UI_DEMO_COUNT } UiDemo;

#define UI_MAIN_SELECT UI_MAIN_STAGE
typedef enum { UI_MAIN, UI_EXTRA_RUN, UI_LASTWORD_RUN, UI_SPELL_PRACTICE_RUN } UiMode;
typedef enum { UI_RUNNING, UI_FINISHED, UI_FAILED, UI_RETRY_READY, UI_BACKEND_ERROR } UiOutcome;
typedef struct { UiMode mode; int showcase; int lastword_id; int main_stage,final_route; } UiLaunch;
typedef struct { int dx,dy,fire,focus,advance,bomb; } UiGameInput;
/* start returns 0 for locked/unavailable without fabricating progress. retry is
 * native LW retry only; other retries are fresh starts with retained records. */
typedef struct { void *context; int (*start)(void*,UiLaunch); UiOutcome (*step)(void*,UiGameInput); int (*retry)(void*); void (*stop)(void*); int (*practice_menu_available)(void*); int (*stress)(void*,int); } UiBackend;
typedef enum { UI_ERROR_GENERIC, UI_ERROR_CPU_DEBT } UiErrorReason;
typedef struct { uint32_t previous,gate; int event_neutral_required; UiState state,return_state; UiLaunch launch; int selection,showcase,lastword_id; int blocked,native_retry; uint64_t ui_ticks,game_steps; UiBackend backend; UiErrorReason error_reason; int attract,attract_exit; uint64_t basic_steps,basic_serial; int invincible; int alpha_show_key,alpha_show_auto; unsigned alpha_show_value; int enemy_details,demo_selection,bitblt_cpu_scalar; } UiShell;
void ui_init(UiShell*,UiBackend);
/* Foreground owner only, after device quiescence and disposal of the old Game. */
void ui_enter_error(UiShell*,UiErrorReason);
/* One sample per UI frame. Fire/confirm rising edge also advances dialogue.
 * Held fire never repeats dialogue advance; UI_ADVANCE is an optional alias. */
void ui_update(UiShell*,uint32_t held);
/* Alternate input endpoint; do not call both entry points in one frame.
 * safe means a uniquely retired, noncoalesced, valid hardware snapshot.
 * First call and every unsafe frame require a later all-neutral safe sample.
 * pressed/released are one-frame latched events, not replayable levels.
 * A completed press must include released if it is no longer physically held.
 * Unsafe data sends only neutral game input, without changing menu selection.
 * Do not switch from legacy to events mid-session without reinitialization. */
void ui_update_events(UiShell*,uint32_t held,uint32_t pressed,
                      uint32_t released,int safe);
int ui_item_count(UiState);
const char *ui_main_stage_name(int);
const char *ui_state_name(UiState);
#endif

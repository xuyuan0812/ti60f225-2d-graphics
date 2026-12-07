#ifndef UI_GAME_ADAPTER_H
#define UI_GAME_ADAPTER_H
#include "ui_shell.h"
#include "../d13/engine/playable.h"
/* Demo-only bounded heap. Native Boss pool remains RB_CAPACITY=1536. */
#define UI_STRESS_ENEMIES 256u
#define UI_STRESS_BULLETS 1024u
#define UI_PURE_STRESS_ENEMIES 384u
#define UI_PURE_STRESS_BULLETS 4096u
#define UI_STRESS_BATCH 8u
#define UI_STRESS_PERIOD 30u
/* Commands:0 LW205,3 Main1,6 pure;1 add8,-1 remove8,2 reset;4/5 prev/next art. */
typedef enum { UI_STRESS_ORB,UI_STRESS_TEARDROP,UI_STRESS_NEEDLE,UI_STRESS_DIAMOND,UI_STRESS_TYPE10,UI_STRESS_LASER,UI_STRESS_ALPHA_ORB,UI_STRESS_STYLE_COUNT } UiStressStyle;
typedef struct {rbt2_pool native;unsigned char grazed[RB_CAPACITY];unsigned despawn_calls[RB_CAPACITY];} UiStressPool;
typedef struct {unsigned enemies,tick,active,emitted,refused,limit_refused,cycles,serial,pure,capacity,style;
 unsigned pool_count;rr_world world;UiStressPool *pools;} UiStress;
void ui_stress_enemy_position(const UiStress*,unsigned,float*,float*);
typedef struct {Game *game; UiStress *stress; cp_records records; int has_records; UiLaunch launch; UiGameInput last_input; rbt_rng practice_rng; int has_practice_rng_seed; int attract,allow_stage_transition;} UiGameAdapter;
/* Diagnostic session identity only; no gameplay state/clock changes. */
extern volatile uint32_t ui_game_session_serial,ui_game_session_exhausted;
UiBackend ui_game_backend(UiGameAdapter*);
void ui_game_dispose(UiGameAdapter*);
#endif

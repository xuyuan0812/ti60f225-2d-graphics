#ifndef TARGET_GAME_COMBINED_H
#define TARGET_GAME_COMBINED_H
#include "target_game_clear.h"
#include "target_game_adv_policy.h"
/* Independent explicit selections. CAPS never qualifies physical memory/cache. */
#define CFLG_CLEAR_POLICY {false,false,false,TARGET_CLEAR_CACHE_UNKNOWN}
#define CFLG_PLAYER_POLICY {false,false,false,TARGET_ADV_CACHE_UNKNOWN}
#define CFLG_STAGE_GUARD_BEGIN UINT32_C(0x02200000)
#define CFLG_STAGE_GUARD_END UINT32_C(0x02200880)
typedef struct {
 TargetGameClear clear;TargetGameAdv advanced;demo9_app_t *app;bool configured;
} TargetGameCombined;
blt_result_t target_game_combined_configure(TargetGameCombined *,demo9_app_t *,
 volatile uint16_t *,const TargetGameClearPolicy *,const TargetGameAdvPolicy *);
blt_result_t target_game_combined_render_present(TargetGameCombined *,demo9_app_t *,
 const UiShell *,const UiGameAdapter *);
#endif

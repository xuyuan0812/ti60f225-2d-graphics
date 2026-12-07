#ifndef TARGET_GAME_ADV_PRESENT_H
#define TARGET_GAME_ADV_PRESENT_H
#include "target_game_render.h"
/* Isolated foreground entry, not enabled by stable main. Caller owns context.
 * Disabled context explicitly selects complete original CPU renderer. */
blt_result_t target_game_adv_render_present(demo9_app_t *,const UiShell *,const UiGameAdapter *,TargetGameAdv *);
#endif

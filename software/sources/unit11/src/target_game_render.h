#ifndef TARGET_GAME_RENDER_H
#define TARGET_GAME_RENDER_H
#include "demo9_app.h"
#include "demo9_keys.h"
#include "target_game.h"
#include "target_game_adv.h"
unsigned target_game_render_bullet_count(const Game *);
/* Draw the captured scene into the supplied back buffer.
 * The foreground owns the mapped buffer until presentation completes. */
blt_result_t target_game_paint(const blt_demo_backend_t *, uint32_t,
                              const UiShell *, const UiGameAdapter *);
/* Sole foreground owner; requires initialized display. On failure freezes the
 * instance; never presents partial pixels or advances game state itself. */
blt_result_t target_game_render(demo9_app_t *,const UiShell *,const UiGameAdapter *);
/* Render entry with the optional accelerated player-sprite backend. */
blt_result_t target_game_render_adv(demo9_app_t *,const UiShell *,const UiGameAdapter *,TargetGameAdv *);
blt_result_t target_basic_presented(demo9_app_t *,const demo9_keys_t *,uint32_t *,uint32_t *,bool);
#endif

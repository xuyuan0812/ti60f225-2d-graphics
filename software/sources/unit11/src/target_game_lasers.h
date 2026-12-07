#ifndef TARGET_GAME_LASERS_H
#define TARGET_GAME_LASERS_H
#include "target_game_render.h"
#include "campaign_stage3.h" /* Provides canonical rl_rect via its program. */
/* Rasterize the pixel-cell coverage of a rotated laser rectangle.
 * The foreground owns the back buffer and handles drawing errors. */
blt_result_t target_game_laser_rect(const blt_demo_backend_t *,uint32_t,
                                  const rl_rect *,uint16_t);
blt_result_t target_game_lasers(const blt_demo_backend_t *,uint32_t,const Game *);
/* Last captured world's active laser bodies; diagnostic overlays are excluded. */
extern uint32_t target_laser_active_count;
#endif

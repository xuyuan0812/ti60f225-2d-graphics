#ifndef TARGET_GAME_ROTATED_POOL_H
#define TARGET_GAME_ROTATED_POOL_H
#include "target_game_sprite.h"
#include "bullet_driver.h"
/* Private renderer contract: the pool stays immutable through capture.
 * Only opaque zero-offset type1/2 runs enter; other visuals use the old path.
 * next is the first unconsumed active slot, or RB_CAPACITY on success.
 * On unsupported geometry it identifies the original scalar fallback slot.
 * No simulation is serviced before the run is committed. */
blt_result_t target_game_rotated_pool_models(const blt_demo_backend_t *,uint32_t,
    const rb_pool *,unsigned start,unsigned *next);
extern volatile uint32_t target_rotated_capture_fused;
extern volatile uint32_t target_rotated_fused_calls,target_rotated_fused_models;
#endif

#ifndef TARGET_GAME_ADV_H
#define TARGET_GAME_ADV_H
#include "target_game_sprite.h"
#define TARGET_GAME_ADV_STAGE UINT32_C(0x02200040)
#define TARGET_GAME_ADV_BYTES 2048u
/* Zero initialize once; sole foreground owner, no ISR/reentrant use.
 * stage_cpu maps exactly STAGE..STAGE+2048; reserve 64B guards outside.
 * This separate mapping MUST be caller-owned, not arbitrary free DDR.
 * Only immutable original32x32 player RGB565/key asset is eligible. */
/* fence is NOT cache clean. Target use requires independently established
 * write-through/uncached CPU writes for both frames and staging. */
typedef enum {TARGET_ADV_CACHE_UNKNOWN=0,TARGET_ADV_CACHE_WRITETHROUGH_OR_UNCACHED=1,
 TARGET_ADV_CACHE_HOST_MODEL=2} TargetGameAdvCache;
typedef struct {
 demo9_app_t *app;volatile uint16_t *stage_cpu;
 bool enabled,busy;uint32_t completed,fallbacks;blt_result_t last_error;
} TargetGameAdv;
blt_result_t target_game_adv_init(TargetGameAdv *,demo9_app_t *,
 volatile uint16_t *,uint32_t physical_address,uint32_t bytes,
 TargetGameAdvCache cache_policy,bool exclusive_reservation);
blt_result_t target_game_adv_frame(TargetGameAdv *,demo9_app_t *,uint32_t frame);
/* After selecting hardware, any error returns fatal BLT_ERR_HW, preserving
 * cause in last_error and freezing display; never interpret it as fallback. */
blt_result_t target_game_adv_sprite(TargetGameAdv *,const blt_demo_backend_t *,
 uint32_t,const target_game_sprite_t *,float,float);
#endif

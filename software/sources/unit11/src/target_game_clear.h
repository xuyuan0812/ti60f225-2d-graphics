#ifndef TARGET_GAME_CLEAR_H
#define TARGET_GAME_CLEAR_H
#include "target_game_render.h"
/* One foreground owner, no ISR/reentrancy. Host flags never qualify hardware. */
typedef enum {TARGET_CLEAR_CACHE_UNKNOWN=0,TARGET_CLEAR_CACHE_WRITETHROUGH_OR_UNCACHED=1,
 TARGET_CLEAR_CACHE_HOST_MODEL=2} TargetGameClearCache;
typedef struct {
 bool physical_ddr_qualified,cpu_dma_visibility_qualified,frame_exclusive_qualified;
 TargetGameClearCache cache_policy;
} TargetGameClearPolicy;
#define CFL2_PLATFORM_POLICY {false,false,false,TARGET_CLEAR_CACHE_UNKNOWN}
typedef struct {
 demo9_app_t *app;bool enabled,busy;uint32_t completed;blt_result_t last_error;
} TargetGameClear;
blt_result_t target_game_clear_configure(TargetGameClear *,demo9_app_t *,const TargetGameClearPolicy *);
blt_result_t target_game_clear_render_present(TargetGameClear *,demo9_app_t *,const UiShell *,const UiGameAdapter *);
#endif

#ifndef TARGET_FOCUS_CANDIDATE_H
#define TARGET_FOCUS_CANDIDATE_H
#include "focus_alpha.h"
#include "target_game_adv.h"
typedef struct {bool requested,physical_ddr_qualified,cpu_dma_visibility_qualified,stage_exclusive_qualified;TargetGameAdvCache cache_policy;} TargetFocusPolicy;
#define TARGET_FOCUS_DEFAULT_POLICY {false,false,false,false,TARGET_ADV_CACHE_UNKNOWN}
/* Global Alpha configuration is owned by the foreground loop. */
/* Validate the application, display and policy pointers. */
blt_result_t target_focus_preflight(demo9_app_t *,volatile uint16_t *,TargetGameAdv *,const TargetFocusPolicy *);
/* Configure the backend from the device capability registers. */
blt_result_t target_focus_configure(demo9_app_t *,volatile uint16_t *,TargetGameAdv *,const TargetFocusPolicy *);
/* Startup treats an unsupported optional backend as disabled.
 * Drawing and completion errors propagate to the foreground owner. */
static inline blt_result_t target_focus_startup_result(blt_result_t rc)
{return rc==BLT_ERR_UNSUPPORTED?BLT_OK:rc;}
bool target_focus_enabled(void);
blt_result_t target_marker_draw_focus_selected(const blt_demo_backend_t *,uint32_t,const TargetMarkerTables *,const TargetMarkerView *);
#endif

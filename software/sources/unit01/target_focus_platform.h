#ifndef TARGET_FOCUS_PLATFORM_H
#define TARGET_FOCUS_PLATFORM_H
#include "target_focus.h"
/* Link one platform policy provider for the selected board.
 * The default provider initializes the legacy policy fields to zero.
 * Backend configuration reads the graphics-device capabilities. */
blt_result_t target_focus_platform_policy(TargetFocusPolicy *out);
/* Startup only. Returns the original provider/configure result, never maps
 * post-commit failures to CPU fallback. Existing caller applies startup_result. */
blt_result_t target_focus_configure_platform(demo9_app_t *,volatile uint16_t *,TargetGameAdv *);
#endif

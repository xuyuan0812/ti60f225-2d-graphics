#include "target_focus_platform.h"
/* Replace this TU explicitly, never a weak-symbol or runtime auto-probe. */
blt_result_t target_focus_platform_policy(TargetFocusPolicy *out)
{
 if(!out)return BLT_ERR_NULL;
 *out=(TargetFocusPolicy)TARGET_FOCUS_DEFAULT_POLICY;
 return BLT_OK;
}

#include "target_focus_platform.h"
blt_result_t target_focus_configure_platform(demo9_app_t *app,
 volatile uint16_t *stage,TargetGameAdv *player)
{
 TargetFocusPolicy policy=TARGET_FOCUS_DEFAULT_POLICY;
 blt_result_t rc=target_focus_platform_policy(&policy);
 if(rc!=BLT_OK)return rc;
 /* Apply the board policy through the shared Alpha configuration entry. */
 return target_focus_configure(app,stage,player,&policy);
}

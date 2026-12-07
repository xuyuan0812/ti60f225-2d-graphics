#include "target_game_adv_present.h"
blt_result_t target_game_adv_render_present(demo9_app_t *app,const UiShell *ui,const UiGameAdapter *game,TargetGameAdv *advanced)
{
 if(!app||!app->display||!advanced)return BLT_ERR_NULL;
 blt_result_t rc=advanced->enabled?target_game_render_adv(app,ui,game,advanced):target_game_render(app,ui,game);
 if(rc!=BLT_OK){app->display->frozen=true;return rc;}
 rc=demo9_display_present(app->display);
 if(rc!=BLT_OK)app->display->frozen=true;
 return rc;
}

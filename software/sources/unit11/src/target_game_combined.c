#include "target_game_combined.h"
/* Internal entry retains the original clear owner/busy/fatal-no-present gate. */
extern blt_result_t target_game_clear_render_present_advanced(TargetGameClear *,demo9_app_t *,const UiShell *,const UiGameAdapter *,TargetGameAdv *);
blt_result_t target_game_combined_configure(TargetGameCombined *c,demo9_app_t *app,
 volatile uint16_t *stage,const TargetGameClearPolicy *clear,const TargetGameAdvPolicy *player)
{
 if(!c||!app||!app->display||!clear||!player)return BLT_ERR_NULL;
 if(c->app||c->configured)return BLT_ERR_BUSY;
 c->app=app; /* Even a rejected configuration is not retried in this instance. */
 blt_result_t rc=target_game_clear_configure(&c->clear,app,clear);
 if(rc==BLT_OK)rc=target_game_adv_configure(&c->advanced,app,stage,player);
 if(rc!=BLT_OK){app->display->frozen=true;return rc;}
 c->configured=true;return BLT_OK;
}
blt_result_t target_game_combined_render_present(TargetGameCombined *c,demo9_app_t *app,
 const UiShell *ui,const UiGameAdapter *game)
{
 if(!c||!app||!app->display)return BLT_ERR_NULL;
 if(!c->configured||c->app!=app){app->display->frozen=true;return BLT_ERR_BUSY;}
 return target_game_clear_render_present_advanced(&c->clear,app,ui,game,&c->advanced);
}

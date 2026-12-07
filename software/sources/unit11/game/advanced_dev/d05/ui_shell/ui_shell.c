#include "ui_shell.h"
#include <string.h>
#include "../menu_contract.h"
#define CONFIRM (UI_FIRE|UI_CONFIRM)
#define CANCEL (UI_BOMB|UI_CANCEL)
#define ACTIONS 2047u
static void enter(UiShell*u,UiState s,uint32_t held){u->state=s;u->selection=0;u->gate=held&ACTIONS;u->blocked=0;if(s!=UI_ERROR)u->error_reason=UI_ERROR_GENERIC;}
static void demo_back(UiShell*u,uint32_t held){enter(u,UI_DEMO_CENTER,held);u->selection=u->demo_selection;}
void ui_enter_error(UiShell*u,UiErrorReason r){enter(u,UI_ERROR,ACTIONS);u->error_reason=r;u->native_retry=0;u->previous=0;u->event_neutral_required=1;}
int ui_item_count(UiState s){switch(s){case UI_DEMO_CENTER:return UI_DEMO_COUNT;case UI_TITLE:case UI_STRESS_PAUSED:return 3;case UI_MODE:return 5;case UI_MAIN_SELECT:return 7;case UI_EXTRA:return 2;case UI_LASTWORD:case UI_SPELL_PRACTICE:return 3;case UI_PAUSED:return 5;case UI_QUIT_CONFIRM:case UI_RESULTS:case UI_GAMEOVER:return 2;default:return 1;}}
const char *ui_state_name(UiState s){static const char*n[]={"TITLE","MODE","EXTRA","LASTWORD","HELP","PLAYING","PAUSED","QUIT_CONFIRM","RESULTS","GAMEOVER","ERROR","SPELL_PRACTICE_S1_NORMAL_SHOT0","MAIN_STAGE_SELECT","DEMO_CENTER","BASIC_DEMO","BOSS_STRESS","ADVANCED_DEMO","ALPHA_SHOWCASE","STRESS_PAUSED"};return s>=0&&s<UI_STATE_COUNT?n[s]:"INVALID";}
const char *ui_main_stage_name(int i){static const char*n[]={"MAIN 1","MAIN 2","MAIN 3","MAIN 4B","MAIN 5","MAIN 6A","MAIN 6B"};return i>=0&&i<7?n[i]:"INVALID";}
void ui_init(UiShell*u,UiBackend b){memset(u,0,sizeof(*u));u->backend=b;u->state=UI_TITLE;u->lastword_id=205;u->launch.lastword_id=205;/* Initially held actions must release once. */u->gate=ACTIONS;u->event_neutral_required=1;}
static void start(UiShell*u,UiLaunch l,uint32_t held){if(!u->backend.start||!u->backend.start(u->backend.context,l)){u->blocked=1;return;}u->launch=l;u->native_retry=0;enter(u,UI_PLAYING,held);}
static void stop(UiShell*u,uint32_t held){if(u->backend.stop)u->backend.stop(u->backend.context);u->native_retry=0;u->invincible=0;enter(u,UI_TITLE,held);}
static void dispatch(UiShell*u,uint32_t held,uint32_t active,uint32_t edge,uint32_t nav_active,int bomb){int nav=0;
 if(u->state==UI_BOSS_STRESS){
  if(edge&UI_PAUSE){enter(u,UI_STRESS_PAUSED,held);return;}
  int cmd=0;if((edge&UI_RIGHT)&&!(nav_active&UI_LEFT))cmd=1;
  else if((edge&UI_LEFT)&&!(nav_active&UI_RIGHT))cmd=-1;
  else if((edge&UI_UP)&&!(nav_active&UI_DOWN))cmd=4;
  else if((edge&UI_DOWN)&&!(nav_active&UI_UP))cmd=5;
  else if(edge&CONFIRM)cmd=2;
  if(cmd){if(!u->backend.stress||!u->backend.stress(u->backend.context,cmd)){if(u->backend.stop)u->backend.stop(u->backend.context);demo_back(u,held);u->blocked=1;}return;}
  if(!u->backend.step||u->backend.step(u->backend.context,(UiGameInput){0})==UI_BACKEND_ERROR){if(u->backend.stop)u->backend.stop(u->backend.context);demo_back(u,held);u->blocked=1;}else ++u->game_steps;return;
 }
 if(u->state==UI_ALPHA_SHOWCASE){
  if(edge&CANCEL){demo_back(u,held);return;}
  if(u->alpha_show_auto){unsigned t=(unsigned)(u->basic_steps%720u);
   u->alpha_show_key=t>=120;
   u->alpha_show_value=t<240?255:t<480?255-(t-240)*255/240:(t-480)*255/240;
  }
  if(edge&CONFIRM){u->alpha_show_auto=0;u->alpha_show_key=!u->alpha_show_key;}
  if((edge&UI_LEFT)&&!(nav_active&UI_RIGHT)){u->alpha_show_auto=0;u->alpha_show_value=u->alpha_show_value>32?u->alpha_show_value-32:0;}
  if((edge&UI_RIGHT)&&!(nav_active&UI_LEFT)){u->alpha_show_auto=0;u->alpha_show_value=u->alpha_show_value<223?u->alpha_show_value+32:255;}
  if(edge&UI_PAUSE){u->alpha_show_auto=!u->alpha_show_auto;if(u->alpha_show_auto)u->basic_steps=0;}
  ++u->basic_steps;return;
 }
 if(u->state==UI_ADVANCED_DEMO){if(edge&CANCEL)demo_back(u,held);else if(edge&CONFIRM)++u->basic_serial;return;}
 if(u->state==UI_BASIC_DEMO){
  if(edge&CANCEL)demo_back(u,held);
  else{if(u->demo_selection==UI_DEMO_BITBLT){
    if((edge&UI_UP)&&!(nav_active&UI_DOWN))u->bitblt_cpu_scalar=1;
    else if((edge&UI_DOWN)&&!(nav_active&UI_UP))u->bitblt_cpu_scalar=0;
    else if((edge&CONFIRM)||((edge&UI_RIGHT)&&!(nav_active&UI_LEFT)))u->selection=(u->selection+1)%3;
    else if((edge&UI_LEFT)&&!(nav_active&UI_RIGHT))u->selection=(u->selection+2)%3;
   }++u->basic_steps;}return;
 }
 if(u->state==UI_PLAYING){UiGameInput in;UiOutcome out;
 if(u->attract&&(edge&(CONFIRM|UI_PAUSE))){u->attract_exit=1;return;}
 if(u->attract){active=edge=0;bomb=0;}if(edge&UI_PAUSE){enter(u,UI_PAUSED,held);return;}/* Suppress transition-held actions until release. */in.dx=!!(active&UI_RIGHT)-!!(active&UI_LEFT);in.dy=!!(active&UI_DOWN)-!!(active&UI_UP);in.fire=!!(active&UI_FIRE);in.focus=!!(active&UI_FOCUS);in.bomb=bomb;in.advance=!!(edge&(UI_ADVANCE|UI_FIRE|UI_CONFIRM));out=u->backend.step?u->backend.step(u->backend.context,in):UI_BACKEND_ERROR;++u->game_steps;
 if(out==UI_FINISHED)enter(u,UI_RESULTS,held);else if(out==UI_FAILED||out==UI_RETRY_READY){u->native_retry=out==UI_RETRY_READY;enter(u,UI_GAMEOVER,held);}else if(out==UI_BACKEND_ERROR)enter(u,UI_ERROR,held);return;}
 /* Cancel wins over confirm; menu navigation does not also activate an item. */
 if(edge&CANCEL){switch(u->state){case UI_DEMO_CENTER:case UI_MODE:enter(u,UI_TITLE,held);break;case UI_EXTRA:case UI_LASTWORD:case UI_SPELL_PRACTICE:case UI_MAIN_SELECT:enter(u,UI_MODE,held);break;case UI_HELP:enter(u,u->return_state,held);break;case UI_PAUSED:enter(u,UI_PLAYING,held);break;case UI_QUIT_CONFIRM:enter(u,UI_PAUSED,held);break;case UI_RESULTS:case UI_GAMEOVER:case UI_ERROR:stop(u,held);break;default:break;}return;}
 if(u->state==UI_PAUSED&&(edge&UI_PAUSE)){enter(u,UI_PLAYING,held);return;}
 if(u->state==UI_STRESS_PAUSED&&(edge&UI_PAUSE)){enter(u,UI_BOSS_STRESS,held);return;}
 if(u->state==UI_LASTWORD&&!!(nav_active&UI_LEFT)!=!!(nav_active&UI_RIGHT)&&(edge&(UI_LEFT|UI_RIGHT))){u->showcase=!u->showcase;u->blocked=0;return;}
 if(!!(nav_active&UI_UP)!=!!(nav_active&UI_DOWN)){if(edge&UI_UP)nav=-1;else if(edge&UI_DOWN)nav=1;}
 if(nav){int n=ui_item_count(u->state);u->selection=(u->selection+n+nav)%n;if(u->state==UI_LASTWORD)u->lastword_id=board3_id(u->selection);u->blocked=0;return;}
 if(!(edge&(CONFIRM|((u->state==UI_DEMO_CENTER)?UI_PAUSE:0))))return;
 switch(u->state){case UI_TITLE:if(u->selection==2)enter(u,UI_DEMO_CENTER,held);else if(u->selection==0)enter(u,UI_MODE,held);else if(u->selection==1){u->return_state=UI_TITLE;enter(u,UI_HELP,held);}break;
 case UI_MODE:switch(u->selection){case 0:enter(u,UI_MAIN_SELECT,held);break;case 1:enter(u,UI_EXTRA,held);break;case 2:enter(u,UI_LASTWORD,held);u->lastword_id=205;u->showcase=0;break;case 3:if(u->backend.practice_menu_available&&u->backend.practice_menu_available(u->backend.context))enter(u,UI_SPELL_PRACTICE,held);else u->blocked=1;break;case 4:u->return_state=UI_MODE;enter(u,UI_HELP,held);break;}break;
 case UI_DEMO_CENTER:u->demo_selection=u->selection;if(u->selection==UI_DEMO_ALPHA_SHOWCASE){if(u->backend.stop)u->backend.stop(u->backend.context);++u->basic_serial;enter(u,UI_ALPHA_SHOWCASE,held);u->basic_steps=0;u->alpha_show_key=0;u->alpha_show_auto=1;u->alpha_show_value=255;break;}if(u->selection==UI_DEMO_ALPHA_COLORPLAY){if(u->backend.stop)u->backend.stop(u->backend.context);++u->basic_serial;enter(u,UI_ADVANCED_DEMO,held);break;}if(u->selection==UI_DEMO_MAIN1_STRESS||u->selection==UI_DEMO_BOSS_STRESS||u->selection==UI_DEMO_PURE_STRESS){if(u->backend.stress&&u->backend.stress(u->backend.context,u->selection==UI_DEMO_PURE_STRESS?6:u->selection==UI_DEMO_MAIN1_STRESS?3:0))enter(u,UI_BOSS_STRESS,held);else u->blocked=1;break;}if(u->demo_selection==UI_DEMO_BITBLT)u->bitblt_cpu_scalar=1;if(u->backend.stop)u->backend.stop(u->backend.context);u->basic_steps=0;++u->basic_serial;enter(u,UI_BASIC_DEMO,held);break;
 case UI_MAIN_SELECT:{if(u->selection<0||u->selection>=7){u->blocked=1;break;}UiLaunch l={UI_MAIN,0,205,u->selection<6?u->selection+1:6,u->selection==6?7:6};start(u,l,held);break;}
 case UI_EXTRA:{UiLaunch l={UI_EXTRA_RUN,u->selection,205};start(u,l,held);break;}
 case UI_LASTWORD:{if(u->selection<0||u->selection>=3||u->lastword_id!=board3_id(u->selection)){u->blocked=1;break;}UiLaunch l={UI_LASTWORD_RUN,u->showcase,u->lastword_id};start(u,l,held);break;}
 case UI_SPELL_PRACTICE:{static const int ids[]={3,7,10};if(u->selection<0||u->selection>=3){u->blocked=1;break;}UiLaunch l={UI_SPELL_PRACTICE_RUN,0,ids[u->selection]};start(u,l,held);break;}
 case UI_HELP:enter(u,u->return_state,held);break;
 case UI_PAUSED:if(u->selection==0)enter(u,UI_PLAYING,held);else if(u->selection==1)u->invincible=!u->invincible;else if(u->selection==2)u->enemy_details=!u->enemy_details;else if(u->selection==3){u->return_state=UI_PAUSED;enter(u,UI_HELP,held);}else enter(u,UI_QUIT_CONFIRM,held);break;
 case UI_STRESS_PAUSED:if(u->selection==0)enter(u,UI_BOSS_STRESS,held);else if(u->selection==1)u->enemy_details=!u->enemy_details;else{if(u->backend.stop)u->backend.stop(u->backend.context);demo_back(u,held);}break;
 case UI_QUIT_CONFIRM:if(u->selection==0)enter(u,UI_PAUSED,held);else stop(u,held);break;
 case UI_RESULTS:case UI_GAMEOVER:if(u->selection==1){stop(u,held);break;}if(u->native_retry){if(u->backend.retry&&u->backend.retry(u->backend.context)){u->native_retry=0;enter(u,UI_PLAYING,held);}else enter(u,UI_ERROR,held);}else start(u,u->launch,held);break;
 case UI_ERROR:stop(u,held);break;default:break;
 }
}

/* Compatibility entry: identical held-derived edges, level bomb, and gates. */
void ui_update(UiShell*u,uint32_t held)
{
 uint32_t edge,active;
 held&=ACTIONS;++u->ui_ticks;u->gate&=held;
 active=held&~u->gate;edge=active&~u->previous;u->previous=held;
 dispatch(u,held,active,edge,active,!!(active&UI_BOMB));
}
/* One retired snapshot per frame. Events are deltas, never synthetic held bits.
 * Snapshot event ordering is unavailable: a previously gated action's entire
 * frame is suppressed even if its release and re-press share that frame. */
void ui_update_events(UiShell*u,uint32_t held,uint32_t pressed,
                      uint32_t released,int safe)
{
 uint32_t prior_gate,active,edge,nav_active;
 held&=ACTIONS;pressed&=ACTIONS;released&=ACTIONS;++u->ui_ticks;
 /* A completed tap must include both edges; do not invent a missing release. */
 if(!safe || (pressed & ~held & ~released)) {
  u->event_neutral_required=1;u->previous=0;u->gate=ACTIONS;
  dispatch(u,0,0,0,0,0);u->gate=ACTIONS;return;
 }
 if(u->event_neutral_required) {
  if(!held)u->event_neutral_required=0;
  u->previous=held;u->gate=held;
  dispatch(u,held,0,0,0,0);return;
 }
 prior_gate=u->gate;u->gate&=held;active=held&~u->gate;
 edge=pressed&~prior_gate;u->previous=held;
 /* Only menu decision logic sees completed direction taps. Gameplay motion,
  * fire and focus always see active physical held, never this navigation mask. */
 nav_active=active|(edge&(UI_UP|UI_DOWN|UI_LEFT|UI_RIGHT));
 /* Preserve existing held bomb semantics; also deliver a completed bomb tap.
  * This is a backend action request, not a fabricated held bitmap. */
 dispatch(u,held,active,edge,nav_active,!!((active|edge)&UI_BOMB));
}


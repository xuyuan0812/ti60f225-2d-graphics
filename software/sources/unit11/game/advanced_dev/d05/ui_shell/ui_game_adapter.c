#define UI_STRESS_SEAMLESS_LOAD 1
#include "ui_game_adapter.h"
#include "../../d04/src/d13/engine/presentation_pacing.h"
#include "../d13/engine/campaign_stage2.h"
#include "../d13/engine/campaign_stage3.h"
#include "../d13/engine/campaign_stage4b.h"
#include "../d13/engine/campaign_stage5.h"
#include "../d13/engine/campaign_final.h"
#include "../d13/engine/campaign_extra.h"
#include "../d13/engine/campaign_lastword.h"
#include <stdlib.h>
#include "../menu_contract.h"
#include "../../d04/board_profile.h"
#include <string.h>
#ifndef UI_GAME_ALLOCATION_BUDGET
#define UI_GAME_ALLOCATION_BUDGET (64u*1024u*1024u)
#endif
/* Per-stage admission only; bounded allocator enforces total live bytes. */
#define BUDGET UI_GAME_ALLOCATION_BUDGET
volatile uint32_t ui_game_session_serial,ui_game_session_exhausted;
static void session_advance(void){
 if(ui_game_session_serial==UINT32_MAX)ui_game_session_exhausted=1;
 else ++ui_game_session_serial;
}
static void preserve(UiGameAdapter*a){if(a->game&&!a->stress&&!a->attract){a->records=a->game->challenge_records;a->has_records=1;a->practice_rng=a->game->source_rng;a->has_practice_rng_seed=1;}}
static void release_game(UiGameAdapter*a){preserve(a);if(a->game){game_destroy(a->game);free(a->game);a->game=0;}}
void ui_game_dispose(UiGameAdapter*a){release_game(a);if(a->stress){rr_index_forget(&a->stress->world);free(a->stress->pools);free(a->stress);}a->stress=0;}
static void stop_game(void*ctx){ui_game_dispose(ctx);}
static int start_game(void*ctx,UiLaunch l){UiGameAdapter*a=ctx;Game*g;int ok=1,d;
 if(l.mode<UI_MAIN||l.mode>UI_SPELL_PRACTICE_RUN||l.showcase<0||l.showcase>1||(l.mode==UI_MAIN&&(l.showcase||l.main_stage<0||l.main_stage>6||(l.final_route!=0&&l.final_route!=6&&l.final_route!=7)))||(l.mode==UI_LASTWORD_RUN&&(!board3_supported(l.lastword_id))))return 0;
 preserve(a);
 /* All implemented entries are available. Native constructors still
    validate IDs, memory, decoded programs and records before replacing Game. */
 if(l.mode==UI_SPELL_PRACTICE_RUN&&(l.showcase||(l.lastword_id!=3&&l.lastword_id!=7&&l.lastword_id!=10)))return 0;
 g=calloc(1,sizeof(*g));if(!g)return 0;game_init(g);g->free_access=1;
 /* Reject a partial constructor before a mode-specific begin clears status.
    Keep the old adapter game and records intact on this failed replacement. */
 if(g->status==3||!g->bombs){game_destroy(g);free(g);return 0;}
 if(a->has_records){g->challenge_records=a->records;for(d=0;d<4;d++){g->route_profile.with_retries[d]=g->challenge_records.earned.with_retries[0][d];g->route_profile.without_retries[d]=g->challenge_records.earned.without_retries[0][d];}ok=cp_run_begin(&g->challenge_records,&g->challenge_run,CP_SOURCE_RULES,CP_GAME,0,1,0);}
 if(ok&&l.mode==UI_MAIN)ok=campaign_main_stage_begin(g,BUDGET,l.main_stage?l.main_stage:1,l.final_route?l.final_route:6);
 if(ok&&l.mode==UI_SPELL_PRACTICE_RUN){if(a->has_practice_rng_seed)g->source_rng=a->practice_rng;ok=campaign_spell_practice_begin(g,BUDGET,l.lastword_id);}
 if(ok&&l.mode==UI_EXTRA_RUN)ok=campaign_extra_begin(g,BUDGET,l.showcase);
 if(ok&&l.mode==UI_LASTWORD_RUN)ok=lw_profile_begin(g,BUDGET,l.lastword_id,l.showcase)==LW_PROFILE_READY;
 if(!ok||g->status==3){game_destroy(g);free(g);return 0;}
 release_game(a);a->game=g;a->launch=l;a->attract=0;memset(&a->last_input,0,sizeof(a->last_input));session_advance();if(l.mode==UI_LASTWORD_RUN)campaign_dialogue_begin(g,1);return 1;
}
#include "ui_stress_native.inc"
static UiOutcome native_step_game(void*ctx,UiGameInput input){UiGameAdapter*a=ctx;Game*g=a->game;Input in={input.dx,input.dy,input.fire,input.focus,input.advance,input.bomb};int ok=1;if(!g)return UI_BACKEND_ERROR;if(a->attract&&g->status==4)return UI_RUNNING;a->last_input=input;game_step(g,in);
 if(a->attract&&g->status==4)return UI_RUNNING;
 /* Stage constructors may release source/geometry owned by the last frame.
    The foreground re-enters here only after that GPU/flip has completed. */
 if(!a->allow_stage_transition&&a->launch.mode==UI_MAIN&&g->status==4&&g->stage>=1&&g->stage<=5&&g->exit.next_stage)return UI_RUNNING;
 if(a->launch.mode==UI_MAIN&&g->status==4){if(g->stage==1&&g->exit.next_stage==2)ok=campaign_stage2_begin(g,BUDGET);else if(g->stage==2&&g->exit.next_stage==3)ok=campaign_stage3_begin(g,BUDGET);else if(g->stage==3&&g->exit.next_stage==4)ok=campaign_stage4b_begin(g,BUDGET);else if(g->stage==4&&g->exit.next_stage==5)ok=campaign_stage5_begin(g,BUDGET);else if(g->stage==5&&(g->exit.next_stage==6||g->exit.next_stage==7))ok=campaign_final_begin(g,BUDGET);}
 if(!ok)g->status=3;
 switch(g->status){case 0:return UI_RUNNING;case 2:case 6:return UI_FAILED;case 4:return UI_FINISHED;case 5:return g->lastword_stage?UI_RETRY_READY:UI_BACKEND_ERROR;default:return UI_BACKEND_ERROR;}
}
static UiOutcome step_game(void*ctx,UiGameInput input){
 UiGameAdapter*a=ctx;if(!a->stress)return native_step_game(ctx,input);
 UiStress*s=a->stress;Game*g=a->game;
 if(!g)return UI_BACKEND_ERROR;
 if(g->status&&g->status!=3)return UI_RUNNING; /* Reset only at the foreground boundary. */
 if(g->status==3)return UI_BACKEND_ERROR;
 /* Identical player/life/timer and native stage step as ordinary play.
    Load/style controls do not move, fire or reset the stationary pilot. */
 UiOutcome outcome=native_step_game(ctx,(UiGameInput){0});
 if(outcome==UI_BACKEND_ERROR||!stress_step(s,g))return UI_BACKEND_ERROR;
 return UI_RUNNING;
}
static int retry_game(void*ctx){UiGameAdapter*a=ctx;if(!a->game)return 0;int id=a->launch.lastword_id;int ordinary=id==3||id==7||id==10;int ok=(a->launch.mode==UI_SPELL_PRACTICE_RUN?(ordinary&&(a->game->free_access||campaign_spell_practice_available(&a->game->challenge_records,id))):board3_supported(id))&&a->game->lastword_stage&&a->game->status==5&&campaign_lastword_retry(a->game,BUDGET);if(ok){memset(&a->last_input,0,sizeof(a->last_input));session_advance();if(!a->stress)campaign_dialogue_begin(a->game,1);}return ok;}
static int practice_menu_available(void*ctx){const UiGameAdapter*a=ctx;(void)a;return 1;}
UiBackend ui_game_backend(UiGameAdapter*a){UiBackend b={0};memset(a,0,sizeof(*a));b.context=a;b.start=start_game;b.step=step_game;b.retry=retry_game;b.stop=stop_game;b.practice_menu_available=practice_menu_available;b.stress=stress_control;return b;}

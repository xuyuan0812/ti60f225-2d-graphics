/* The foreground calls this only after the preceding GPU/flip has finished.
 * Retired controller snapshots only request changes; they never free Game. */
volatile uint32_t target_attract_enabled=1,target_attract_active;
volatile uint32_t target_attract_remaining,target_attract_starts,target_attract_restarts,target_attract_exits;
static uint64_t attract_started_at,attract_last_activity;
static int attract_clock_started,attract_activity;
static int attract_direction=1;
static int attract_horizontal_input(float x)
{
    if(x>=352.0f)attract_direction=-1;
    else if(x<=32.0f)attract_direction=1;
    return attract_direction;
}
#define ATTRACT_CLOCK_HZ UINT64_C(100000000)
#define ATTRACT_DURATION (ATTRACT_CLOCK_HZ*300u)

static void attract_note_sample(CrResult result,const JsSnapshot *sample)
{
    if(result!=CR_OBSERVED_RETIRED||!sample)return;
    int analog=sample->axes_valid&&
        (sample->lx<=80||sample->lx>=176||sample->ly<=80||sample->ly>=176||
         sample->rx<=80||sample->rx>=176||sample->ry<=80||sample->ry>=176);
    if(sample->digital.held||sample->digital.pressed||sample->digital.released||analog)
        attract_activity=1;
}
static void attract_title(void)
{
    js_bridge_disarm(&joystick_bridge);
    native_backend.stop(native_backend.context);
    game_adapter->attract=0;
    game_shell.state=UI_TITLE;game_shell.selection=0;
    game_shell.previous=0;game_shell.gate=2047u;
    game_shell.event_neutral_required=1;game_shell.blocked=game_shell.native_retry=0;
    game_shell.attract=game_shell.attract_exit=game_shell.invincible=0;
    target_attract_active=target_attract_remaining=0;
    target_marker_clock_reset(&marker_clock);marker_game=0;
    ++target_attract_exits;
}
static int attract_begin(uint64_t now)
{
    int restarting=game_shell.attract;
    UiLaunch launch={UI_MAIN,0,205,1,6};
    js_bridge_disarm(&joystick_bridge);
    if(!native_backend.start(native_backend.context,launch))return 0;
    game_adapter->attract=1;game_adapter->game->stress_immunity=1;
    /* Only this fresh attract Game starts at the left patrol endpoint. */
    game_adapter->game->x=32.0f;game_adapter->game->option_x=32.0f;
    game_adapter->game->road.player.x=32.0f;attract_direction=1;
    game_shell.launch=launch;game_shell.state=UI_PLAYING;game_shell.selection=0;
    game_shell.previous=0;game_shell.gate=2047u;game_shell.event_neutral_required=1;
    game_shell.attract=1;game_shell.attract_exit=0;
    attract_started_at=now;target_attract_remaining=300;target_attract_active=1;
    ++target_attract_starts;if(restarting)++target_attract_restarts;
    target_marker_clock_reset(&marker_clock);marker_game=0;
    return 1;
}
static int attract_foreground(uint64_t now,unsigned key_activity)
{
    if(!started||title_bridge_busy)return 0;
    if(!attract_clock_started){
        attract_clock_started=1;attract_last_activity=now;
        if(target_attract_enabled&&!key_activity&&!attract_activity)return attract_begin(now);
    }
    if(attract_activity||key_activity||game_shell.attract_exit){
        attract_activity=0;attract_last_activity=now;
        if(game_shell.attract){attract_title();return 1;}
        return 0;
    }
    if(!target_attract_enabled){
        if(game_shell.attract){attract_title();return 1;}
        return 0;
    }
    if(game_adapter->stress)return 0;
    if(game_shell.attract){
        uint64_t elapsed=now-attract_started_at;
        target_attract_remaining=elapsed>=ATTRACT_DURATION?0:
            (uint32_t)((ATTRACT_DURATION-elapsed+ATTRACT_CLOCK_HZ-1)/ATTRACT_CLOCK_HZ);
        if(elapsed>=ATTRACT_DURATION)return attract_begin(now);
    }else if(now-attract_last_activity>=ATTRACT_DURATION){
        if(attract_begin(now))return 1;
        attract_last_activity=now;
    }
    return 0;
}

volatile uint32_t target_stage_wait_active,target_stage_wait_remaining,target_stage_wait_forced;
static Game *stage_wait_game;
static int stage_wait_stage;
static uint32_t stage_wait_session;
static uint64_t stage_wait_elapsed,stage_wait_last;
static int stage_wait_foreground(uint64_t now)
{
    Game *g=game_adapter->game;
    int eligible=g&&!game_shell.attract&&!game_adapter->stress&&game_adapter->launch.mode==UI_MAIN&&
        g->stage>=1&&g->stage<=5&&g->ending_started&&
        (!g->status||(g->status==4&&g->exit.next_stage));
    if(!eligible){target_stage_wait_active=target_stage_wait_remaining=0;stage_wait_game=0;return 0;}
    if(stage_wait_game!=g||stage_wait_stage!=g->stage||stage_wait_session!=ui_game_session_serial){
        stage_wait_game=g;stage_wait_stage=g->stage;stage_wait_session=ui_game_session_serial;
        stage_wait_elapsed=0;stage_wait_last=now;
    }else{
        if(game_shell.state==UI_PLAYING)stage_wait_elapsed+=now-stage_wait_last;
        stage_wait_last=now;
    }
    const uint64_t limit=ATTRACT_CLOCK_HZ*10u;
    target_stage_wait_active=1;
    target_stage_wait_remaining=stage_wait_elapsed>=limit?0:
        (uint32_t)((limit-stage_wait_elapsed+ATTRACT_CLOCK_HZ-1)/ATTRACT_CLOCK_HZ);
    if(game_shell.state==UI_PLAYING&&stage_wait_elapsed>=limit){
        if(g->status==4){
            game_adapter->allow_stage_transition=1;
            UiOutcome out=native_backend.step(native_backend.context,(UiGameInput){0});
            game_adapter->allow_stage_transition=0;
            target_stage_wait_active=target_stage_wait_remaining=0;stage_wait_game=0;
            if(out==UI_BACKEND_ERROR)ui_enter_error(&game_shell,UI_ERROR_GENERIC);
            return 1;
        }
        ++target_stage_wait_forced;
        if(!campaign_finish_stage_wait(g)){ui_enter_error(&game_shell,UI_ERROR_GENERIC);return 1;}
    }
    return 0;
}
int target_game_foreground(uint64_t now,unsigned key_activity)
{
    if(!started||title_bridge_busy)return 0;
    int changed=attract_foreground(now,key_activity);
    if(changed){target_stage_wait_active=target_stage_wait_remaining=0;stage_wait_game=0;return 1;}
    if(game_adapter->stress&&game_adapter->game&&game_shell.state==UI_BOSS_STRESS&&
       game_adapter->game->status&&game_adapter->game->status!=3){
        ++game_adapter->stress->cycles;
        if(!native_backend.stress(native_backend.context,2))ui_enter_error(&game_shell,UI_ERROR_GENERIC);
        return 1;
    }
    changed=stage_wait_foreground(now);
    if(game_adapter->game)
        game_adapter->game->stress_immunity=game_adapter->attract||game_adapter->stress!=0||game_shell.invincible;
    return changed;
}

/* Only a confirmed CPU debt overflow may retire this owner. The board caller
 * must prove all devices and queued source references quiescent before entry. */
#pragma GCC push_options
#pragma GCC optimize ("Os")
TaResult target_game_accounted_recover_error(TargetTitleClock clock,void *ctx)
{
 const GameCadence *c=&title_accounting.cadence;
 if(!started||!title_mode||title_bridge_busy||title_epoch_exhausted||
    title_owner_epoch==UINT64_MAX||!title_accounting.initialized||
    title_owner_epoch!=title_accounting.epoch||
    title_accounting.in_callback||!title_accounting.frozen||title_accounting.reason!=TA_CLOCK_FAULT||
    !c->fault||c->fault_delta>2*GAME_CLOCK_HZ||c->phase>=GAME_CLOCK_HZ||c->debt>GAME_DEBT_MAX)return TA_REFUSED_OWNER;
 uint64_t due=(c->phase+c->fault_delta*GAME_STEP_HZ)/GAME_CLOCK_HZ;
 if(due+c->debt<=GAME_DEBT_MAX)return TA_REFUSED_OWNER;
 uint64_t now;
 if(!clock||!clock(ctx,&now))return TA_CLOCK_FAULT;
 js_bridge_disarm(&joystick_bridge);
 ui_game_dispose(game_adapter);
 target_bench_replay_enabled=0;
 target_marker_clock_reset(&marker_clock);marker_game=0;
 ui_enter_error(&game_shell,UI_ERROR_CPU_DEBT);
 /* Disposal is outside the new UI owner's clock, not excluded gameplay time. */
 if(!clock(ctx,&now))return TA_CLOCK_FAULT;
 TitleAccounting next={0};
 TaResult result=ta_init(&next,title_owner_epoch+1,now);
 if(result!=TA_IDLE)return result;
 ++title_owner_epoch;title_accounting=next;title_bridge_frozen=0;
 return TA_IDLE;
}
#pragma GCC pop_options

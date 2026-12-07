/* No device reset, guessed cancellation, buffer ownership repair or thawing of
 * a frozen display. This path is only for a completed frame's CPU debt abort. */
volatile uint32_t app_recovery_count,app_recovery_last_tick,app_recovery_last_debt;
#pragma GCC push_options
#pragma GCC optimize ("Os")
static int app_recover_debt_error(void)
{
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
 TitleAccounting account;target_game_accounted_diagnostics(&account);
 if(!account.frozen||account.reason!=TA_CLOCK_FAULT||display.frozen||
    !display.buffers.initialized||display.buffers.flip_pending||
    !blt_demo_queue_quiescent())return 0;
 uint32_t front=display.buffers.front_addr,back=display.buffers.back_addr;
 if(!((front==DEMO9_FRAME_A&&back==DEMO9_FRAME_B)||
      (front==DEMO9_FRAME_B&&back==DEMO9_FRAME_A)))return 0;
 if((mmio_read(0,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR))||
    mmio_read(0,BLT_REG_ERROR_CODE)||mmio_read(0,BLT_REG_DISP_CTRL)!=BLT_DISP_ENABLE||
    (mmio_read(0,BLT_REG_DISP_STATUS)&(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID|
        BLT_DISP_PENDING|BLT_DISP_ERROR|BLT_DISP_UNDERFLOW))!=(BLT_DISP_ENABLED|BLT_DISP_ACTIVE_VALID)||
    mmio_read(0,BLT_REG_DISP_ERROR_CODE)||mmio_read(0,BLT_REG_DISP_ACTIVE_ADDR)!=front)return 0;
 const UiGameAdapter *a=target_game_adapter();
 uint32_t tick=a&&a->game?a->game->tick:0;
 if(target_game_accounted_recover_error(title_clint_clock,0)!=TA_IDLE)return 0;
 app_recovery_last_tick=tick;app_recovery_last_debt=account.cadence.debt;++app_recovery_count;
 app_present_service_failure=BLT_OK;title_account_result=TA_IDLE;title_account_steps=0;
 if(app_history_state==1){app_history_state=4;app_history_end=demo9_ticks();}
 return 1;
#else
 return 0;
#endif
}
#pragma GCC pop_options

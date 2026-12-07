/* Foreground failure only. Snapshot before target_game_stop frees the Game.
 * First failure wins; observing accounting never polls or commits its clock. */
enum {
 APP_FAULT_QUEUE_HW=1,APP_FAULT_QUEUE_TIME,APP_FAULT_QUEUE_POLLS,
 APP_FAULT_SERVICE,APP_FAULT_ACCOUNTING,APP_FAULT_RENDER,APP_FAULT_FINAL,
 APP_FAULT_CADENCE
};
volatile uint32_t app_fault_site,app_fault_rc,app_fault_game_live,app_fault_ui;
volatile uint32_t app_fault_stage,app_fault_tick,app_fault_game_status,app_fault_source_stage;
volatile uint32_t app_fault_debt,app_fault_cadence_fault,app_fault_reason,app_fault_accounting_frozen;
volatile uint32_t app_fault_account_result,app_fault_account_steps,app_fault_service_failure;
volatile uint32_t app_fault_polls,app_fault_gpu_status,app_fault_gpu_error;
volatile uint32_t app_fault_display_status,app_fault_display_error;
volatile uint64_t app_fault_elapsed,app_fault_clock_last,app_fault_clock_phase,app_fault_clock_delta;
static blt_result_t app_record_fault(unsigned site,blt_result_t rc,uint64_t elapsed,unsigned polls)
{
 if(rc==BLT_OK||app_fault_site)return rc;
 const UiGameAdapter*adapter=target_game_adapter();const Game*g=adapter?adapter->game:NULL;
 const UiShell*shell=target_game_shell();
 app_fault_rc=(uint32_t)rc;app_fault_game_live=g!=NULL;app_fault_ui=shell?(uint32_t)shell->state:0;
 app_fault_stage=g?(uint32_t)g->stage:0;app_fault_tick=g?g->tick:0;
 app_fault_game_status=g?g->status:0;app_fault_source_stage=g?(uint32_t)g->source_stage_index:0;
 app_fault_elapsed=elapsed;app_fault_polls=polls;
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
 TitleAccounting account;target_game_accounted_diagnostics(&account);
 app_fault_debt=account.cadence.debt;app_fault_cadence_fault=(uint32_t)account.cadence.fault;
 app_fault_reason=(uint32_t)account.reason;app_fault_accounting_frozen=account.frozen;
 app_fault_clock_last=account.cadence.last;app_fault_clock_phase=account.cadence.phase;
 app_fault_clock_delta=account.cadence.fault_delta;
 app_fault_account_result=title_account_result;app_fault_account_steps=title_account_steps;
#endif
 app_fault_service_failure=(uint32_t)app_present_service_failure;
 app_fault_gpu_status=mmio_read(0,BLT_REG_STATUS);app_fault_gpu_error=mmio_read(0,BLT_REG_ERROR_CODE);
 app_fault_display_status=mmio_read(0,BLT_REG_DISP_STATUS);app_fault_display_error=mmio_read(0,BLT_REG_DISP_ERROR_CODE);
 app_fault_site=site; /* Publish after all context has been copied. */
 return rc;
}

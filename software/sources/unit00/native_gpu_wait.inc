/* The three runtime command transports share the same bounded completion and
 * service policy. CPU geometry repair stays outside this WAIT phase. */
#pragma GCC push_options
#pragma GCC optimize ("Os")
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
volatile uint32_t app_late_gpu_service_enabled=1;
/* Diagnostic policy switch is configured before _start, not cleared with BSS. */
__attribute__((section(".data"))) volatile uint32_t app_gpu_single_step=1;
volatile uint32_t app_late_gpu_service_calls,app_late_gpu_service_steps;
static uint32_t gpu_logic_service_frame=UINT32_MAX;
#endif
static blt_result_t native_gpu_wait_owned(uint64_t began,bool service,bool queue_fault)
{
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
 const bool single_step=app_gpu_single_step!=0;
#endif
 for(unsigned polls=0;polls<2000000u;polls++){
  uint32_t status=mmio_read(0,BLT_REG_STATUS);
  if(status&BLT_STATUS_ERROR)return queue_fault?
   app_record_fault(APP_FAULT_QUEUE_HW,BLT_ERR_HW,demo9_ticks()-began,polls):BLT_ERR_HW;
  if((status&BLT_STATUS_DONE)&&!(status&BLT_STATUS_BUSY)){
   SCT_EVENT(SCT_GPU_DONE,status,polls,0,0);
   mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);return BLT_OK;
  }
  if(demo9_ticks()-began>=UINT64_C(200000000))return queue_fault?
   app_record_fault(APP_FAULT_QUEUE_TIME,BLT_ERR_TIMEOUT,demo9_ticks()-began,polls):BLT_ERR_TIMEOUT;
#ifdef TARGET_TITLE_ACCOUNTING_OPT_IN
  bool serve=service&&(!single_step||gpu_logic_service_frame!=app_presents||app_wait_pipeline)&&present_logic_ready(NULL),late=false;
  /* A >16.67ms step already prevents60Hz logic. In that measured slow case,
     refusing all service after the33ms deadline leaves the CPU spinning while
     immutable jobs run. Overlap one next step per frame across all transports.
     Timely service keeps its original policy; a frame which already serviced
     any GPU-wait step cannot gain an extra late one. */
  if(service&&!serve&&app_late_gpu_service_enabled&&gpu_logic_service_frame!=app_presents&&
     app_perf_last_present_ticks&&app_perf_last_logic_ticks>UINT32_C(1666666)&&
     app_present_service_failure==BLT_OK&&target_game_shell()->state==UI_PLAYING&&
     target_game_accounted_pending(demo9_ticks())!=0){serve=true;late=true;}
  if(serve){
   SCT_EVENT(SCT_GPU_SERVE,status,late,app_perf_last_logic_ticks,polls);
   gpu_logic_service_frame=app_presents;
   uint32_t previous_steps=app_present_logic_steps;
   uint64_t before=demo9_ticks();present_logic_service(NULL);
   demo9_perf_present_service_ticks+=demo9_ticks()-before;
   if(late){++app_late_gpu_service_calls;app_late_gpu_service_steps+=app_present_logic_steps-previous_steps;}
  }
#else
  (void)service;
#endif
 }
 return queue_fault?app_record_fault(APP_FAULT_QUEUE_POLLS,BLT_ERR_TIMEOUT,
   demo9_ticks()-began,2000000u):BLT_ERR_TIMEOUT;
}
static blt_result_t native_gpu_wait(uint64_t began,bool service,bool queue_fault)
{
 unsigned trace_previous=schedule_trace_phase;schedule_trace_phase=SCT_GPU_PHASE;
 SCT_EVENT(SCT_GPU_BEGIN,service,queue_fault,0,0);
 unsigned previous=target_live_perf_enter(TARGET_PERF_WAIT,demo9_ticks());
 blt_result_t rc=native_gpu_wait_owned(began,service,queue_fault);
 target_live_perf_leave(previous,demo9_ticks());
 if(rc!=BLT_OK)SCT_EVENT(SCT_ERROR,(uint32_t)rc,0,0,0);
 schedule_trace_phase=trace_previous;return rc;
}
#pragma GCC pop_options

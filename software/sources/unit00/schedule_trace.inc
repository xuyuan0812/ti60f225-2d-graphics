/* Diagnostic-only bounded DDR log. State0 waiting,1 recording,2 sealed,3 overflow.
 * Starts at a captured model, seals only after a complete presented frame.
 * No cadence polls, input sampling, ISR writer, allocation or printf here. */
/* The debugger sets this before _start; CRT must not zero it with BSS. */
__attribute__((section(".data"))) volatile uint32_t schedule_trace_enabled=0;
volatile uint32_t schedule_trace_first=21400,schedule_trace_last=21600;
volatile uint32_t schedule_trace_state,schedule_trace_count,schedule_trace_overflow,schedule_trace_phase;
__attribute__((used,retain,aligned(64))) volatile ScheduleTraceEvent schedule_trace_buffer[4096];
__attribute__((used,retain)) const uint32_t schedule_trace_layout[4]={1,40,4096,100000000};
static uint32_t trace_decision_frame[3],trace_decision_reason[3];
void schedule_trace_at(uint64_t now,uint32_t kind,uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
 if(!schedule_trace_enabled||schedule_trace_state>=2)return;
 if(!schedule_trace_state){
  if(kind!=SCT_MODEL||app_pc_current_tick<schedule_trace_first)return;
  schedule_trace_state=1;
 }
 uint32_t count=schedule_trace_count;
 if(count>=4096){schedule_trace_overflow=1;demo9_to_device();schedule_trace_state=3;demo9_to_device();return;}
 volatile ScheduleTraceEvent *e=&schedule_trace_buffer[count];
 e->ticks=now;e->kind=kind|(schedule_trace_phase<<16);e->frame=app_presents+1;
 e->steps=app_perf_steps;e->tick=app_pc_current_tick;e->a=a;e->b=b;e->c=c;e->d=d;
 schedule_trace_count=count+1;
 if(kind==SCT_FRAME_END&&app_pc_current_tick>=schedule_trace_last){
  /* CPU cache is write-through. Publish seal only after completed DDR stores;
     the host exports only a sealed immutable log after the observation halts. */
  demo9_to_device();schedule_trace_state=2;demo9_to_device();
 }
}
void schedule_trace_decision(uint32_t reason,uint32_t pending,uint64_t now)
{
 if(!schedule_trace_active())return;
 unsigned phase=schedule_trace_phase;if(phase>2)return;
 if(trace_decision_frame[phase]==app_presents+1&&trace_decision_reason[phase]==reason)return;
 trace_decision_frame[phase]=app_presents+1;trace_decision_reason[phase]=reason;
 schedule_trace_at(now,SCT_READY,reason,pending,app_perf_last_logic_ticks,
     (uint32_t)(now-app_perf_last_present_ticks));
}

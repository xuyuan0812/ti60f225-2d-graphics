#ifndef SCHEDULE_TRACE_H
#define SCHEDULE_TRACE_H
#include <stdint.h>
enum { SCT_MODEL=1,SCT_LOGIC_BEGIN,SCT_LOGIC_END,SCT_GPU_BEGIN,SCT_GPU_DONE,
 SCT_GPU_SERVE,SCT_READY,SCT_FOREGROUND,SCT_FLIP_REQUEST,SCT_FLIP_DONE,
 SCT_FLIP_SERVE,SCT_FRAME_END,SCT_ERROR };
enum { SCT_FOREGROUND_PHASE,SCT_GPU_PHASE,SCT_FLIP_PHASE };
typedef struct {uint64_t ticks;uint32_t kind,frame,steps,tick,a,b,c,d;} ScheduleTraceEvent;
_Static_assert(sizeof(ScheduleTraceEvent)==40,"schedule trace ABI");
extern volatile uint32_t schedule_trace_enabled,schedule_trace_first,schedule_trace_last;
extern volatile uint32_t schedule_trace_state,schedule_trace_count,schedule_trace_overflow,schedule_trace_phase;
void schedule_trace_at(uint64_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
void schedule_trace_decision(uint32_t,uint32_t,uint64_t);
static inline int schedule_trace_active(void){return schedule_trace_enabled&&schedule_trace_state==1;}
/* No extra MMIO or clock reads outside the recording interval. Sole foreground writer. */
#define SCT_EVENT(k,a,b,c,d) do{if(schedule_trace_active())schedule_trace_at(demo9_ticks(),k,a,b,c,d);}while(0)
#endif

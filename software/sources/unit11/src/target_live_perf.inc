#include "target_live_perf.h"
#include <string.h>
/* Keep the monitor compact in the fixed pre-stack application region. */
#pragma GCC push_options
#pragma GCC optimize ("Os")
typedef struct {uint64_t tag;uint32_t frames,steps,ticks[3];} LivePerfBucket;
static struct {
 LivePerfBucket bucket[6];
 uint64_t origin,last,bin_ticks,last_present,max_gap,published_bin;
 uint32_t clock_hz,session;
 volatile uint32_t phase;
 unsigned ready,bad_clock,have_present;
} live_perf;
TargetPerfHudSnapshot target_live_perf_snapshot_v1;
/* Lifetime counters share the foreground phase book, but not its clipped HUD
 * bins or per-owner reset. External readers use the published sample ring. */
static uint64_t live_perf_totals[3];
static void live_perf_reset(uint64_t now,uint32_t hz,uint32_t session,unsigned phase)
{
 memset(&live_perf,0,sizeof live_perf);
 for(unsigned i=0;i<6;i++)live_perf.bucket[i].tag=UINT64_MAX;
 live_perf.origin=live_perf.last=now;live_perf.clock_hz=hz;live_perf.bin_ticks=hz/5;
 live_perf.session=session;live_perf.phase=phase;live_perf.ready=1;
 live_perf.published_bin=UINT64_MAX;
}
int target_live_perf_init(uint64_t now,uint32_t hz,uint32_t session)
{
 memset(live_perf_totals,0,sizeof live_perf_totals);
 memset(&live_perf,0,sizeof live_perf);memset(&target_live_perf_snapshot_v1,0,sizeof target_live_perf_snapshot_v1);
 if(hz<5||hz%5)return 0;
 live_perf_reset(now,hz,session,TARGET_PERF_IDLE);return 1;
}
int target_live_perf_enabled(void){return live_perf.ready!=0;}
unsigned target_live_perf_phase(void){return live_perf.phase;}
static LivePerfBucket *live_perf_bucket(uint64_t tag)
{
 LivePerfBucket *b=&live_perf.bucket[tag%6];
 if(b->tag!=tag){memset(b,0,sizeof *b);b->tag=tag;}
 return b;
}
static void live_perf_advance(uint64_t now)
{
 if(!live_perf.ready||live_perf.bad_clock)return;
 uint64_t delta=now-live_perf.last;
 if(delta>UINT64_MAX/2){live_perf.bad_clock=1;return;}
 uint64_t first=live_perf.last-live_perf.origin,last=now-live_perf.origin;
 if(last<first){live_perf.bad_clock=1;return;}
 if(live_perf.phase>=TARGET_PERF_LOGIC&&live_perf.phase<=TARGET_PERF_WAIT)
  live_perf_totals[live_perf.phase-1]+=delta;
 /* Old data outside the retained window cannot affect a later publication. */
 if(last-first>6*live_perf.bin_ticks)first=last-6*live_perf.bin_ticks;
 while(first<last){
  uint64_t tag=first/live_perf.bin_ticks,end=(tag+1)*live_perf.bin_ticks;
  if(end>last)end=last;
  LivePerfBucket *b=live_perf_bucket(tag);
  if(live_perf.phase>=TARGET_PERF_LOGIC&&live_perf.phase<=TARGET_PERF_WAIT)
   b->ticks[live_perf.phase-1]+=(uint32_t)(end-first);
  first=end;
 }
 live_perf_bucket(last/live_perf.bin_ticks);live_perf.last=now;
}
int target_live_perf_totals(uint64_t now,uint64_t ticks[3])
{
 if(!ticks||!live_perf.ready||live_perf.bad_clock)return 0;
 live_perf_advance(now);
 if(live_perf.bad_clock)return 0;
 for(unsigned i=0;i<3;i++)ticks[i]=live_perf_totals[i];
 return 1;
}
static void live_perf_select(uint64_t now,uint32_t session)
{
 if(live_perf.session!=session)
  live_perf_reset(now,live_perf.clock_hz,session,live_perf.phase);
}
unsigned target_live_perf_enter(unsigned phase,uint64_t now)
{
 if(!live_perf.ready)return TARGET_PERF_IDLE;
 live_perf_advance(now);unsigned previous=live_perf.phase;
 if(phase>TARGET_PERF_WAIT){live_perf.bad_clock=1;return previous;}
 live_perf.phase=phase;return previous;
}
void target_live_perf_leave(unsigned previous,uint64_t now)
{
 if(!live_perf.ready)return;
 live_perf_advance(now);
 if(previous>TARGET_PERF_WAIT){live_perf.bad_clock=1;return;}
 live_perf.phase=previous;
}
static LivePerfBucket *live_perf_event(uint64_t now)
{
 uint64_t relative=now-live_perf.origin;
 /* Completed events at a boundary belong to (window_start,window_end]. */
 return live_perf_bucket((relative?relative-1:0)/live_perf.bin_ticks);
}
void target_live_perf_step(uint64_t now,uint32_t session,unsigned completed)
{
 if(!live_perf.ready)return;
 live_perf_advance(now);live_perf_select(now,session);
 if(!live_perf.bad_clock)live_perf_event(now)->steps+=completed;
}
void target_live_perf_present(uint64_t now,uint32_t frame_session)
{
 if(!live_perf.ready)return;
 live_perf_advance(now);
 /* A prior owner's immutable frame may retire after a serviced retry. It
  * must not reset the new owner's book or become its first rendered frame. */
 if(live_perf.bad_clock||frame_session!=live_perf.session)return;
 live_perf_event(now)->frames++;
 if(live_perf.have_present){uint64_t gap=now-live_perf.last_present;if(gap>live_perf.max_gap)live_perf.max_gap=gap;}
 live_perf.last_present=now;live_perf.have_present=1;
}
void target_live_perf_capture(uint64_t now,uint32_t session,uint32_t tick,
 uint32_t bullets,uint32_t debt,uint32_t path,uint32_t alpha)
{
 if(!live_perf.ready)return;
 live_perf_advance(now);live_perf_select(now,session);
 uint64_t age=now-live_perf.origin,tag=age/live_perf.bin_ticks;
 uint64_t gap=live_perf.have_present?now-live_perf.last_present:0;
 unsigned state=tag<5?TARGET_PERF_STARTING:TARGET_PERF_VALID;
 if(live_perf.bad_clock||(live_perf.have_present?gap>live_perf.clock_hz:age>=live_perf.clock_hz))state=TARGET_PERF_STALE;
 /* Path metadata describes prior work. It must not trigger a repaint which
  * changes that path and publishes again inside the same 200ms bin. */
 if(tag==live_perf.published_bin&&target_live_perf_snapshot_v1.session==session&&
    target_live_perf_snapshot_v1.state==state)return;
 TargetPerfHudSnapshot value={0};
 value.version=1;value.serial=target_live_perf_snapshot_v1.serial+1;if(!value.serial)++value.serial;
 value.session=session;value.state=state;value.clock_hz=live_perf.clock_hz;value.sampled_ticks=now;
 value.max_gap_ticks=gap>live_perf.max_gap?gap:live_perf.max_gap;
 value.tick=tick;value.bullets=bullets;value.debt=debt;value.path=path;value.alpha=alpha;
 if(tag>=5&&!live_perf.bad_clock){
  uint32_t frames=0,steps=0;uint64_t times[3]={0};
  for(uint64_t i=tag-5;i<tag;i++){
   const LivePerfBucket *b=&live_perf.bucket[i%6];
   if(b->tag!=i)continue;
   frames+=b->frames;steps+=b->steps;
   for(unsigned phase=0;phase<3;phase++)times[phase]+=b->ticks[phase];
  }
  value.fps_x10=frames*10;value.logic_hz_x10=steps*10;
  if(frames){
   value.logic_us=(uint32_t)(times[0]*UINT64_C(1000000)/live_perf.clock_hz/frames);
   value.draw_us=(uint32_t)(times[1]*UINT64_C(1000000)/live_perf.clock_hz/frames);
   value.wait_us=(uint32_t)(times[2]*UINT64_C(1000000)/live_perf.clock_hz/frames);
  }
 }
 target_live_perf_snapshot_v1=value;live_perf.published_bin=tag;
}
const TargetPerfHudSnapshot *target_live_perf_snapshot(void){return &target_live_perf_snapshot_v1;}
#pragma GCC pop_options

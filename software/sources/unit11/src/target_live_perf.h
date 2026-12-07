#ifndef TARGET_LIVE_PERF_H
#define TARGET_LIVE_PERF_H
#include <stdint.h>
#include <stddef.h>
enum { TARGET_PERF_IDLE, TARGET_PERF_LOGIC, TARGET_PERF_DRAW, TARGET_PERF_WAIT };
enum { TARGET_PERF_STARTING, TARGET_PERF_VALID, TARGET_PERF_STALE };
enum { TARGET_PERF_PATH_UNKNOWN, TARGET_PERF_PATH_CPU, TARGET_PERF_PATH_CPU_HW };
enum { TARGET_PERF_ALPHA_CPU, TARGET_PERF_ALPHA_HW, TARGET_PERF_ALPHA_REFUSED };
typedef struct {
 uint32_t version,serial,session,state,clock_hz;
 uint32_t fps_x10,logic_hz_x10,logic_us,draw_us,wait_us;
 uint32_t tick,bullets,debt,path,alpha;
 uint64_t sampled_ticks,max_gap_ticks;
} TargetPerfHudSnapshot;
_Static_assert(sizeof(TargetPerfHudSnapshot)==80&&offsetof(TargetPerfHudSnapshot,sampled_ticks)==64,
 "live HUD snapshot ABI");
/* Single foreground owner. Phase calls must nest; ISRs never mutate this book.
 * Publication uses the latest FIVE completed 200ms bins: an exact one-second
 * window, refreshed at most 200ms later. Times are exclusive wall-clock ticks,
 * and all three displayed phase values are microseconds per presented frame. */
int target_live_perf_init(uint64_t now,uint32_t clock_hz,uint32_t session);
int target_live_perf_enabled(void);
/* One atomic read for the existing timer ISR; never mutates the book. */
unsigned target_live_perf_phase(void);
/* Foreground-only exact lifetime LOGIC/DRAW/WAIT ticks since init. Advances to
 * now without publishing HUD; owner changes retain totals. Invalid clock or
 * NULL output returns0 and leaves the output untouched. */
int target_live_perf_totals(uint64_t now,uint64_t ticks[3]);
unsigned target_live_perf_enter(unsigned phase,uint64_t now);
void target_live_perf_leave(unsigned previous,uint64_t now);
void target_live_perf_step(uint64_t now,uint32_t session,unsigned completed);
/* Only after confirmed successful presentation; pass the captured frame owner. */
void target_live_perf_present(uint64_t now,uint32_t frame_session);
void target_live_perf_capture(uint64_t now,uint32_t session,uint32_t tick,
 uint32_t bullets,uint32_t debt,uint32_t path,uint32_t alpha);
/* Frozen for this paint: serviced logic updates the book, not this snapshot.
 * External 64-bit reads require a halted CPU, as for the legacy sample ring. */
const TargetPerfHudSnapshot *target_live_perf_snapshot(void);
#endif

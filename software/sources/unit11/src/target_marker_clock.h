#ifndef TARGET_MARKER_CLOCK_H
#define TARGET_MARKER_CLOCK_H
#include <stdint.h>
typedef struct {
 uint32_t last_tick,edge_tick;
 double alpha,start_alpha;
 unsigned seen,edge_valid,focus;
} TargetMarkerClock;
void target_marker_clock_reset(TargetMarkerClock *);
/* Sole foreground after EACH logical UI/game step; never called by renderer. */
void target_marker_clock_observe(TargetMarkerClock *,int,uint32_t,int);
unsigned target_marker_clock_alpha8(const TargetMarkerClock *);
#endif

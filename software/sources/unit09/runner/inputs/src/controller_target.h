#ifndef CONTROLLER_TARGET_H
#define CONTROLLER_TARGET_H
#include "readback.h"
/* Only foreground interactive() calls start/poll; never call from an ISR.
 * Existing trap() must call fixup before its fatal branch. No ISR polling. */
void controller_target_start(void);
/* Exactly one foreground consumer per frame. Output is zero on failure.
 * Never pair this call with the removed demo counter poll. */
CrResult controller_target_sample(CrSample *sample);
int controller_target_fixup(uint32_t cause);
/* state: 0 unstarted, 1 enabled, 2 identity unavailable, 3 recovery required. */
extern volatile uint32_t controller_state, controller_result;
extern volatile uint32_t controller_faults, controller_fault_address;
#endif

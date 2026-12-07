#ifndef JOYSTICK_TARGET0300_ADAPTER_H
#define JOYSTICK_TARGET0300_ADAPTER_H
#include "joystick_snapshot.h"
/* SOURCE ONLY: exclusive foreground consumer; never sample from an ISR.
 * Link instead of legacy controller_target.o, never alongside it.
 * The existing trap must retain this exact fixup entry before its fatal branch.
 * Caller supplies valid nonnull output; successful value is a bounded-batch copy,
 * not an atomic reset-safe commit or permission to reuse across future frames.
 */
int controller_target_fixup(uint32_t cause);
/* 0 unstarted, 1 enabled, 2 unavailable, 3 sticky recovery required. */
extern volatile uint32_t controller_state, controller_result;
extern volatile uint32_t controller_faults, controller_fault_address;
#endif

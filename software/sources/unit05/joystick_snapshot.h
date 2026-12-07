#ifndef JOYSTICK_OWNED_SNAPSHOT_H
#define JOYSTICK_OWNED_SNAPSHOT_H
#include "readback.h"
/* Controller capture passed to the fixed-step game loop.
 * Digital state and axes share one observed capture token.
 * The caller owns a value copy for its synchronous batch of up to four steps.
 * A single producer tracks capture and retirement state.
 * Reset generations and sticky status are checked with each capture.
 * Platform callbacks supply controller status and register access.
 * Failed reads return the corresponding status to the foreground loop.
 */
typedef struct {
 CrSample digital;
 uint32_t mode,axes_valid;
 uint8_t rx,ry,lx,ly;
} JsSnapshot;
typedef struct { CrOwner core; } JsOwner;
void js_owner_init(JsOwner*);
CrResult js_sample(JsOwner*,CrBus*,JsSnapshot*);
/* Platform entry points for initializing and reading controller captures. */
void joystick_snapshot_start(void);
CrResult joystick_snapshot_take(JsSnapshot *out);
#endif

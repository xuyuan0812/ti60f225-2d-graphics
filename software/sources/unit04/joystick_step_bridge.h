#ifndef JOYSTICK_STEP_BRIDGE_H
#define JOYSTICK_STEP_BRIDGE_H
#include "joystick_snapshot.h"
#include "joystick_policy.h"
#include "ui_shell.h"
typedef struct {
 JpState policy;
 UiBackend inner;
 int prepared,consumed,eligible,dx,dy;
 uint32_t raw_directions;
} JsBridge;
int js_bridge_init(JsBridge*,UiBackend);
UiBackend js_bridge_backend(JsBridge*);
/* Must run before EACH logical shell update, with this batch's coherent copy.
 * Failure returns UNSAFE to the existing shell too; sticky result preserved.
 */
CrResult js_bridge_prepare(JsBridge*,const UiShell*,CrResult,const JsSnapshot*,int fresh_sample);
void js_bridge_finish(JsBridge*,const UiShell*);
void js_bridge_disarm(JsBridge*);
#endif

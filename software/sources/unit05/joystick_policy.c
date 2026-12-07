#include "joystick_policy.h"

static int absolute(int value) { return value < 0 ? -value : value; }
static int analog_mode(uint8_t mode) { return mode == 0x73 || mode == 0x79; }
static int axis(int previous, int delta, int engage, int release)
{
    if (delta <= -engage) return -1;
    if (delta >= engage) return 1;
    if (previous < 0 && delta < -release) return -1;
    if (previous > 0 && delta > release) return 1;
    return 0;
}
int jp_init(JpState *state, JpConfig config)
{
    if (!state) return 0;
    *state = (JpState){0};
    if (!config.release || config.release >= config.engage ||
        config.engage > config.center_x || config.engage > 255-config.center_x ||
        config.engage > config.center_y || config.engage > 255-config.center_y)
        return 0;
    state->config = config;
    state->initialized = 1;
    return 1;
}
JpOutput jp_take(JpState *state, JpSample sample)
{
    JpOutput out = {0};
    if (!state || !state->initialized) return out;
    if (!sample.safe) {
        state->armed=0; state->x=0; state->y=0; state->mode=0;
        return out;
    }
    out.held=sample.held; out.pressed=sample.pressed;
    if (!sample.axes_valid || !analog_mode(sample.mode)) {
        /* Digital and unsupported axis modes never manufacture analog motion.
         * Button safety and supported packet format remain caller obligations. */
        state->armed=0; state->x=0; state->y=0; state->mode=sample.mode;
    } else {
        int dx=(int)sample.lx-state->config.center_x;
        int dy=(int)sample.ly-state->config.center_y;
        if (state->mode != sample.mode) {
            state->armed=0; state->x=0; state->y=0;
        }
        state->mode=sample.mode;
        if (!state->armed) {
            /* Do not arm on a deflected stick after reconnect or mode change. */
            if (absolute(dx)<=state->config.release && absolute(dy)<=state->config.release)
                state->armed=1;
        } else {
            state->x=axis(state->x,dx,state->config.engage,state->config.release);
            state->y=axis(state->y,dy,state->config.engage,state->config.release);
        }
    }
    /* Per-axis D-pad priority. Both opposing buttons cancel and suppress stick
     * on that axis. This preserves the existing opposite-button behavior. */
    out.dx=(sample.held&(JP_LEFT|JP_RIGHT)) ?
        !!(sample.held&JP_RIGHT)-!!(sample.held&JP_LEFT) : state->x;
    out.dy=(sample.held&(JP_UP|JP_DOWN)) ?
        !!(sample.held&JP_DOWN)-!!(sample.held&JP_UP) : state->y;
    out.analog_armed=state->armed;
    return out;
}

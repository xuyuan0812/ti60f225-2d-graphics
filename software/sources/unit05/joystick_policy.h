#ifndef JOYSTICK_POLICY_H
#define JOYSTICK_POLICY_H
#include <stdint.h>
/* Original isolated proposal. No MMIO, allocation, game engine, or IO. */
enum { JP_UP=1u<<4, JP_RIGHT=1u<<5, JP_DOWN=1u<<6, JP_LEFT=1u<<7 };
typedef struct {
    uint8_t center_x, center_y, engage, release;
} JpConfig;
typedef struct {
    JpConfig config;
    int initialized, armed, x, y;
    uint8_t mode;
} JpState;
typedef struct {
    /* Caller must prove these values belong to the SAME accepted safe snapshot.
     * safe is not a substitute for a token/lease/retirement transport protocol. */
    int safe, axes_valid;
    uint16_t held, pressed;
    uint8_t mode, lx, ly;
} JpSample;
typedef struct {
    uint16_t held, pressed; /* Untouched original buttons; NEVER synthesize edges. */
    int dx, dy, analog_armed;
} JpOutput;
int jp_init(JpState *state, JpConfig config);
JpOutput jp_take(JpState *state, JpSample sample);
#endif

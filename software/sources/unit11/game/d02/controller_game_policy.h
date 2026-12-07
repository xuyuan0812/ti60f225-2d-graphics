#ifndef CONTROLLER_GAME_POLICY_H
#define CONTROLLER_GAME_POLICY_H
#include "ui_shell.h"
/* Portable proposal, no MMIO and no UI state machine changes. */
typedef struct { int neutral_seen; } CgPolicy;
typedef struct { uint32_t held, pressed; UiGameInput game; } CgInput;
static inline uint32_t cg_map(uint32_t buttons)
{
    uint32_t out = 0;
    if (buttons & (1u<<4)) out |= UI_UP;
    if (buttons & (1u<<5)) out |= UI_RIGHT;
    if (buttons & (1u<<6)) out |= UI_DOWN;
    if (buttons & (1u<<7)) out |= UI_LEFT;
    if (buttons & (1u<<14)) out |= UI_FIRE | UI_CONFIRM;
    if (buttons & (1u<<8)) out |= UI_FOCUS; /* L2 */
    if (buttons & (1u<<13)) out |= UI_BOMB | UI_CANCEL; /* O */
    if (buttons & (1u<<9)) out |= UI_BOMB; /* R2 backup */
    if (buttons & (1u<<3)) out |= UI_PAUSE;
    return out;
}
static inline CgInput cg_take(CgPolicy *policy, int safe,
                              uint32_t held, uint32_t pressed)
{
    CgInput out = {0, 0, {0,0,0,0,0,0}};
    if (!safe) { policy->neutral_seen = 0; return out; }
    if (!policy->neutral_seen) {
        if ((held & 0xffffu) == 0) policy->neutral_seen = 1;
        return out;
    }
    out.held = cg_map(held);
    out.pressed = cg_map(pressed);
    out.game.dx = !!(out.held & UI_RIGHT) - !!(out.held & UI_LEFT);
    out.game.dy = !!(out.held & UI_DOWN) - !!(out.held & UI_UP);
    out.game.fire = !!(out.held & UI_FIRE);
    out.game.focus = !!(out.held & UI_FOCUS);
    out.game.advance = !!(out.pressed & UI_CONFIRM);
    out.game.bomb = !!(out.pressed & UI_BOMB);
    return out;
}
#endif

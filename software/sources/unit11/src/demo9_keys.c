#include "demo9_keys.h"

void demo9_keys_init(demo9_keys_t *keys, uint32_t raw, uint64_t now)
{
    keys->candidate = keys->stable = raw & 3u;
    keys->armed = 0;
    keys->changed[0] = keys->changed[1] = now;
    keys->presses[0] = keys->presses[1] = 0;
}

void demo9_keys_sample(demo9_keys_t *keys, uint32_t raw, uint64_t now)
{
    uint32_t i;
    for (i = 0; i < 2; i++) {
        uint32_t bit = 1u << i;
        if ((raw ^ keys->candidate) & bit) {
            keys->candidate ^= bit;
            keys->changed[i] = now;
        }
        if (now - keys->changed[i] < DEMO9_KEY_DEBOUNCE_TICKS) continue;
        if (raw & bit) {
            keys->stable |= bit;
            keys->armed |= bit;
        } else if (keys->stable & bit) {
            keys->stable &= ~bit;
            if (keys->armed & bit) keys->presses[i]++;
            keys->armed &= ~bit;
        }
    }
}

void demo9_controls_init(demo9_controls_t *controls)
{
    controls->mode = 1;
    controls->sprites = 64;
    controls->consumed[0] = controls->consumed[1] = 0;
}

uint32_t demo9_controls_apply(demo9_controls_t *controls,
                               const demo9_keys_t *keys, bool safe_boundary)
{
    uint32_t applied = 0;
    if (!safe_boundary) return 0;
    if (controls->consumed[0] != keys->presses[0]) {
        controls->mode ^= 1u;
        controls->consumed[0]++;
        applied |= DEMO9_KEY0;
    }
    if (controls->consumed[1] != keys->presses[1]) {
        controls->sprites = controls->sprites == 32 ? 64 :
                            controls->sprites == 64 ? 128 : controls->sprites == 128 ? 256 : 32;
        controls->consumed[1]++;
        applied |= DEMO9_KEY1;
    }
    return applied;
}

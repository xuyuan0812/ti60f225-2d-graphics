#ifndef DEMO9_KEYS_H
#define DEMO9_KEYS_H

#include <stdbool.h>
#include <stdint.h>

#define DEMO9_KEY0 1u
#define DEMO9_KEY1 2u
#define DEMO9_KEY_DEBOUNCE_TICKS UINT64_C(3000000) /* 30 ms at 100 MHz. */

typedef struct {
    uint32_t candidate, stable, armed;
    uint64_t changed[2];
    volatile uint32_t presses[2]; /* ISR writes; main only reads. */
} demo9_keys_t;

typedef struct {
    uint32_t mode, sprites; /* Same values as demo9_mode_t: CPU=0, HW=1. */
    uint32_t consumed[2];
} demo9_controls_t;

/* A key held at startup is ignored until it has been stably released. */
void demo9_keys_init(demo9_keys_t *keys, uint32_t raw, uint64_t now);
void demo9_keys_sample(demo9_keys_t *keys, uint32_t raw, uint64_t now);
void demo9_controls_init(demo9_controls_t *controls);
/* Consume at most one event per key, only after successful frame presentation. */
uint32_t demo9_controls_apply(demo9_controls_t *controls,
                               const demo9_keys_t *keys, bool safe_boundary);

#endif

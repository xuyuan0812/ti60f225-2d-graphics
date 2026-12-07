#ifndef DEMO9_KEY_TIMER_H
#define DEMO9_KEY_TIMER_H

#include "demo9_keys.h"

void demo9_key_timer_start(demo9_keys_t *keys);
void demo9_key_timer_interrupt(void);
void demo9_key_timer_stop(void);

#endif

#ifndef LASTWORD_LASER_H
#define LASTWORD_LASER_H
#include "../d20/laser.h"
typedef struct {float fraction[RL_CAPACITY];int state[RL_CAPACITY],timer[RL_CAPACITY],active[RL_CAPACITY];} rwl_clock;
int rwl_tick(rl_pool*,rwl_clock*,float,rl_probe_fn,void*);
#endif

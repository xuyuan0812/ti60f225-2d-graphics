#ifndef EXTRA_LASER_H
#define EXTRA_LASER_H
#include "../d20/laser.h"
typedef struct {float fraction[RL_CAPACITY];int state[RL_CAPACITY],timer[RL_CAPACITY],active[RL_CAPACITY];} rxl_clock;
int rxl_tick(rl_pool*,rxl_clock*,float,rl_probe_fn,void*);
#endif

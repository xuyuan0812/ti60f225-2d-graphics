#ifndef FINAL_LASER_H
#define FINAL_LASER_H
#include "../d20/laser.h"
typedef struct {float fraction[RL_CAPACITY];int state[RL_CAPACITY],timer[RL_CAPACITY],active[RL_CAPACITY];} r6l_clock;
void r6l_tick(rl_pool*,r6l_clock*,float,rl_probe_fn,void*);
#endif

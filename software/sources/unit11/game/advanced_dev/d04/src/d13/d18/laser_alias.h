#ifndef FINAL_STAGE_SOURCE_LASER_ALIAS_H
#define FINAL_STAGE_SOURCE_LASER_ALIAS_H
#include "../d20/laser.h"
/* SpawnLaserPattern returns &lasers[256] on exhaustion. Forming/storing that
   one-past pointer is defined; dereferencing it is not. Preserve its identity,
   never collapse it to NULL or overwrite a live laser. */
#define R3L_ONE_PAST RL_CAPACITY
static inline rl_result r6l_create(rl_pool*p,rl_slots*s,const rl_desc*d,rl_vec player){
 rl_result r=rl_create(p,s,d,player);
 if(r==RL_FULL)s->slot[s->selected]=R3L_ONE_PAST;
 return r;
}
/* Existing rl_command validates every dereferenced index before access.
   SELECT116 and clear-aliases154 do not dereference and remain safe. */
static inline int r6l_command(rl_pool*p,rl_slots*s,int op,int slot,float a,float b,rl_vec world,rl_vec player){return rl_command(p,s,op,slot,a,b,world,player);}
#endif

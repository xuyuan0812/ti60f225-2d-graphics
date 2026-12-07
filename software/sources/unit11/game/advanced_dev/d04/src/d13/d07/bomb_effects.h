#ifndef BOMB_EFFECTS_H
#define BOMB_EFFECTS_H
#include "bomb.h"
#include <stdint.h>
typedef struct {int remaining;float fraction;} BbEffectSlot;
typedef struct {BbEffectSlot slot[512];unsigned cursor; rfc_timer shake[32];unsigned char shaking[32];int error;} BbEffectPool;
typedef struct {void*context;float(*random_range)(void*,float);uint32_t(*random_bounded)(void*,uint32_t);} BbEffectHost;
void bb_effect_pool_init(BbEffectPool*);
int bb_effect_pool_event(BbEffectPool*,int,const BbEffectHost*);
void bb_effect_pool_tick(BbEffectPool*,float,int);
int bb_effect_pool_shake(BbEffectPool*,float,int,int,const BbEffectHost*);
#endif

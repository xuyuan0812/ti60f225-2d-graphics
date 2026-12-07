#ifdef __riscv
#include "math_pair.h"
#endif
#include <stdlib.h>
#include <stdbool.h>
typedef struct {uint32_t angle,valid;float cosine,sine;} LaserBasis;
static LaserBasis *laser_basis_entries;
static LaserBasis laser_basis_fallback;
static bool laser_basis_attempted;
static uint8_t laser_basis_next[256];
volatile uint32_t target_laser_basis_hits,target_laser_basis_misses;
void target_laser_basis_open(void)
{
    if(laser_basis_attempted)return;
    laser_basis_attempted=true;laser_basis_entries=calloc(1024,sizeof *laser_basis_entries);
}
static const LaserBasis *laser_basis_find(float angle)
{
    target_laser_basis_open();
    if(!laser_basis_entries){
        ++target_laser_basis_misses;
#ifdef __riscv
        campaign_sincos_pair(angle,&laser_basis_fallback.cosine,&laser_basis_fallback.sine);
#else
        laser_basis_fallback.cosine=cosf(angle);laser_basis_fallback.sine=sinf(angle);
#endif
        return &laser_basis_fallback;
    }
    uint32_t bits;memcpy(&bits,&angle,sizeof bits);
    uint32_t hash=bits*UINT32_C(0x846ca68b);hash^=hash>>16;unsigned set=hash&255u;
    LaserBasis *slot=NULL;
    for(unsigned way=0;way<4;way++){
        LaserBasis *entry=laser_basis_entries+set*4u+way;
        if(entry->valid&&entry->angle==bits){++target_laser_basis_hits;return entry;}
        if(!entry->valid)slot=entry;
    }
    ++target_laser_basis_misses;
    if(!slot)slot=laser_basis_entries+set*4u+(laser_basis_next[set]++&3u);
    slot->angle=bits;
#ifdef __riscv
    campaign_sincos_pair(angle,&slot->cosine,&slot->sine);
#else
    slot->cosine=cosf(angle);slot->sine=sinf(angle);
#endif
    slot->valid=1;return slot;
}

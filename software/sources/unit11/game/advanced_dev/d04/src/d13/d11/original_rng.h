#ifndef ORIGINAL_RNG_H
#define ORIGINAL_RNG_H
#include <stdint.h>
typedef struct {uint16_t seed;uint32_t generation_count;} rbt_rng;
uint16_t rbt_rng_u16(rbt_rng *);
uint32_t rbt_rng_u32(rbt_rng *);
uint32_t rbt_rng_bounded(rbt_rng *,uint32_t);
float rbt_rng_unit(rbt_rng *);
float rbt_rng_angle(rbt_rng *); /* Resolved10082 at a binary32 operand store */
#endif

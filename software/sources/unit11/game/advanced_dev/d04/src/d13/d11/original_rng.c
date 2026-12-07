#include "original_rng.h"
#include <float.h>
#if LDBL_MANT_DIG < 64
#error Original x87 intermediate requires at least64 mantissa bits
#endif
uint16_t rbt_rng_u16(rbt_rng*r){uint16_t t=(uint16_t)((r->seed^0x9630u)-0x6553u);r->seed=(uint16_t)(((t&0xc000u)>>14)+(uint32_t)t*4);r->generation_count++;return r->seed;}
uint32_t rbt_rng_u32(rbt_rng*r){uint32_t hi=rbt_rng_u16(r);return (hi<<16)|rbt_rng_u16(r);}
uint32_t rbt_rng_bounded(rbt_rng*r,uint32_t range){return range?rbt_rng_u32(r)%range:0;}
float rbt_rng_unit(rbt_rng*r){return (float)((double)rbt_rng_u32(r)*0x1p-32);}
float rbt_rng_angle(rbt_rng*r){/* Both source constants share mantissa13176795. Their exact expression is
 K*(u32-2^31)*2^-53, a signed55-bit integer times an exact power of two.
 Casting that integer first gives the same final binary32 rounding. */
 int64_t product=((int64_t)rbt_rng_u32(r)-INT64_C(2147483648))*INT64_C(13176795);return (float)product*0x1p-53f;}

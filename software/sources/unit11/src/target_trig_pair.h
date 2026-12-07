#ifndef TARGET_TRIG_PAIR_H
#define TARGET_TRIG_PAIR_H
#include <stdint.h>
#include <math.h>
/* This target's Newlib sin/cos use the same reducer and kernel entry points.
 * Share only reduction, retaining each kernel, quadrant and signed-zero rule. */
#if defined(__riscv_flen) && __riscv_flen >= 64
extern int __ieee754_rem_pio2(double,double *);
extern double __kernel_cos(double,double);
extern double __kernel_sin(double,double,int);
#include "target_kernel_pair.h"
#endif
static __attribute__((noinline,optimize("O3"))) void target_trig_pair(double x,double *cosine,double *sine)
{
#if defined(__riscv_flen) && __riscv_flen >= 64
    union {double d;uint64_t u;} bits={.d=x};
    unsigned high=(unsigned)(bits.u>>32)&UINT32_C(0x7fffffff);
    /* Match the installed wrappers' high-word boundary, including its tail. */
    if(high<=UINT32_C(0x3fe921fb)){
        target_kernel_pair(x,0.0,0,cosine,sine);return;
    }
    if(high<UINT32_C(0x7ff00000)){
        double y[2];unsigned quadrant=(unsigned)__ieee754_rem_pio2(x,y)&3u;
        double c,s;target_kernel_pair(y[0],y[1],1,&c,&s);
        switch(quadrant){
        case 0:*cosine=c;*sine=s;break;
        case 1:*cosine=-s;*sine=c;break;
        case 2:*cosine=-c;*sine=-s;break;
        default:*cosine=s;*sine=-c;break;
        }
        return;
    }
#endif
    *cosine=cos(x);*sine=sin(x);
}
#endif

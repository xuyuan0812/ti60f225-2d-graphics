#ifndef TARGET_VECTOR_GEOMETRY_H
#define TARGET_VECTOR_GEOMETRY_H
#include "bitblt_demo_backends.h"
#include <math.h>
#ifndef __riscv
#include <fenv.h>
#endif

/* Read-only lookup: never allocates, replaces a memo or changes simulation. */
int rb_vector_cached_coefficients(float angle,double *cosine,double *sine);
static inline int32_t vector_geometry_floor(double v)
{
#if defined(__riscv_flen) && __riscv_flen >= 64
    int32_t r;__asm__("fcvt.w.d %0,%1,rdn":"=r"(r):"f"(v));return r;
#else
    return (int32_t)floor(v);
#endif
}
/* Dedicated formula: degrees=-90-(double)angle*(180/PI), |angle|<=4.
 * Its original reduced trig coefficients differ from (-sin(angle),cos(angle))
 * by far less than2e-10, including decimal15 and binary64 operation rounding.
 * Dimension guard2^-22 exceeds16 times that bound. Q16 guard2^-10 exceeds
 * 23*2e-10*65536 plus operation rounding. Boundary cases keep original math.
 * This produces identical integer geometry; it does not quantize angles. */
static __attribute__((noinline,optimize("O3"))) int target_vector_geometry(float angle,double cosine,
    double sine,blt_demo_affine_t *out)
{
    if(!(angle>=-4.0f&&angle<=4.0f))return 0;
#if defined(__riscv_flen) && __riscv_flen >= 64
    unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));if(mode)return 0;
#elif !defined(__riscv)
    if(fegetround()!=FE_TONEAREST)return 0;
#else
    return 0;
#endif
    double a=-sine,b=cosine,extent=8*(fabs(a)+fabs(b));
    int base=vector_geometry_floor(extent);double fraction=extent-base;
    if(fraction<=0x1p-22||fraction>=1-0x1p-22)return 0;
    unsigned width=2*(base+1);if(width<16||width>24)return 0;
    double values[4]={a*65536.0+.5,b*65536.0+.5,
        (8.0-(width-1)*(a+b)*.5)*65536.0+.5,
        (8.0-(width-1)*(a-b)*.5)*65536.0+.5};
    int32_t q[4];
    for(unsigned i=0;i<4;i++){
        q[i]=vector_geometry_floor(values[i]);double distance=values[i]-q[i];
        if(distance<=0x1p-10||distance>=1-0x1p-10)return 0;
    }
    *out=(blt_demo_affine_t){{q[0],q[1],q[2],-q[1],q[0],q[3]},width,width};
    return 1;
}
#endif

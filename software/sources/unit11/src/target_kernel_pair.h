#ifndef TARGET_KERNEL_PAIR_H
#define TARGET_KERNEL_PAIR_H
#include <stdint.h>
#include <math.h>
extern volatile uint32_t target_trig_interleave_enabled;
/* Polynomial coefficients and formula order from Newlib k_sin.c/k_cos.c:
 * https://github.com/mirror/newlib-cygwin/tree/master/newlib/libm/math
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 * Developed at SunPro, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice
 * is preserved.
 * ====================================================
 * Explicit FMAs reproduce this target's linked Newlib instruction graphs.
 * Independent sine/cosine polynomial chains can be scheduled together.
 */
static __attribute__((always_inline)) inline void
target_kernel_pair(double x,double y,int tail,double *cosine,double *sine)
{
    union {double d;uint64_t u;} bits={.d=x};
    unsigned high=(unsigned)(bits.u>>32)&UINT32_C(0x7fffffff);
    unsigned mode;__asm__ volatile("csrr %0,frm":"=r"(mode));
    if(!target_trig_interleave_enabled||mode||high<UINT32_C(0x3e400000)){
        *cosine=__kernel_cos(x,y);*sine=__kernel_sin(x,y,tail);return;
    }
    const double S1=-1.66666666666666324348e-01;
    const double S2= 8.33333333332248946124e-03;
    const double S3=-1.98412698298579493134e-04;
    const double S4= 2.75573137070700676789e-06;
    const double S5=-2.50507602534068634195e-08;
    const double S6= 1.58969099521155010221e-10;
    const double C1= 4.16666666666666019037e-02;
    const double C2=-1.38888888888741095749e-03;
    const double C3= 2.48015872894767294178e-05;
    const double C4=-2.75573143513906633035e-07;
    const double C5= 2.08757232129817482790e-09;
    const double C6=-1.13596475577881948265e-11;
    double z=x*x;
    double rs=__builtin_fma(z,S6,S5);
    double rc=__builtin_fma(z,C6,C5);
    double v=x*z;
    rs=__builtin_fma(rs,z,S4);rc=__builtin_fma(rc,z,C4);
    rs=__builtin_fma(rs,z,S3);rc=__builtin_fma(rc,z,C3);
    rs=__builtin_fma(rs,z,S2);rc=__builtin_fma(rc,z,C2);
    rc=__builtin_fma(rc,z,C1);
    double cr=z*rc;
    double xy=x*y;
    double correction=__builtin_fma(z,cr,-xy);
    double c;
    if(high<UINT32_C(0x3fd33333)){
        c=1.0-__builtin_fma(z,0.5,-correction);
    }else{
        union {double d;uint64_t u;} q;
        q.u=(uint64_t)(high-UINT32_C(0x00200000))<<32;
        double qx=high>UINT32_C(0x3fe90000)?0.28125:q.d;
        double hz=__builtin_fma(z,0.5,-qx);
        double a=1.0-qx;
        c=a-(hz-correction);
    }
    double s;
    if(!tail){
        double r=__builtin_fma(z,rs,S1);
        s=__builtin_fma(r,v,x);
    }else{
        double vr=v*rs;
        double r=__builtin_fma(y,0.5,-vr);
        r=__builtin_fma(r,z,-y);
        r=__builtin_fma(v,-S1,r);
        s=x-r;
    }
    *cosine=c;*sine=s;
}
#endif

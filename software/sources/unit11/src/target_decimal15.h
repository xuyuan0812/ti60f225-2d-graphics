#ifndef TARGET_DECIMAL15_H
#define TARGET_DECIMAL15_H
#include <stdint.h>
/* Private rotation coefficients: finite sin/cos values bounded by about1.
 * Their scaled magnitude is below2^50. At2^52 the double spacing is1, so an
 * explicit RNE add rounds to the same ties-even integer as the original code.
 * The multiply/divide retain the caller's rounding mode; frm is not changed. */
static inline double decimal15(double v)
{
    double scaled=v*1e15;
#if defined(__riscv_flen) && __riscv_flen >= 64
    double magnitude=__builtin_fabs(scaled),magic=0x1p52,sum,rounded;
    __asm__("fadd.d %0,%1,%2,rne":"=f"(sum):"f"(magnitude),"f"(magic));
    __asm__("fsub.d %0,%1,%2,rne":"=f"(rounded):"f"(sum),"f"(magic));
    if(scaled<0&&rounded!=0)rounded=-rounded;
    return rounded/1e15;
#else
    int64_t n=(int64_t)scaled;double f=scaled-(double)n;
    if(f>0.5||(f==0.5&&n%2))++n;
    else if(f< -0.5||(f== -0.5&&n%2))--n;
    return (double)n/1e15;
#endif
}
#endif

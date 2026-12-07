#ifndef TARGET_MATH_BITS_H
#define TARGET_MATH_BITS_H
#include <stdint.h>
#include <float.h>
#include <math.h>
/* RV32IM has no FP exception/status register. Classify IEEE representations
 * directly instead of calling software floating-point comparators per field.
 * GCC permits union representation reads in C; no pointer aliasing is used. */
_Static_assert(sizeof(float)==4&&FLT_RADIX==2&&FLT_MANT_DIG==24,"binary32 required");
_Static_assert(sizeof(double)==8&&DBL_MANT_DIG==53,"binary64 required");
static inline int target_finite_f(float value)
{
#if defined(__riscv_flen) && __riscv_flen >= 32
 /* Inline asm hides literal dimensions from constant folding. */
 if(!__builtin_constant_p(value)){
 unsigned category;__asm__("fclass.s %0,%1":"=r"(category):"f"(value));
 return (category&0x381u)==0;
 }
#endif
 union {float f;uint32_t u;} v={.f=value};return (v.u&UINT32_C(0x7f800000))!=UINT32_C(0x7f800000);
}
static inline int target_finite_d(double value)
{
#if defined(__riscv_flen) && __riscv_flen >= 64
 if(!__builtin_constant_p(value)){
 unsigned category;__asm__("fclass.d %0,%1":"=r"(category):"f"(value));
 return (category&0x381u)==0;
 }
#endif
 union {double f;uint64_t u;} v={.f=value};return (v.u&UINT64_C(0x7ff0000000000000))!=UINT64_C(0x7ff0000000000000);
}
/* FCLASS is pure, including for signaling NaNs. Combine its categories before
 * testing when a transaction needs every input finite; no short-circuit side
 * effects are lost and the target avoids a branch after each component. */
static inline unsigned target_float_categories(float value)
{
#if defined(__riscv_flen) && __riscv_flen >= 32
 unsigned category;__asm__("fclass.s %0,%1":"=r"(category):"f"(value));return category;
#else
 union {float f;uint32_t u;} v={.f=value};
 return (v.u&UINT32_C(0x7f800000))==UINT32_C(0x7f800000)?0x100u:0;
#endif
}
static inline int target_finite_2f(float a,float b)
{return ((target_float_categories(a)|target_float_categories(b))&0x381u)==0;}
static inline int target_finite_4f(float a,float b,float c,float d)
{return ((target_float_categories(a)|target_float_categories(b)|
          target_float_categories(c)|target_float_categories(d))&0x381u)==0;}
static inline int target_finite_l(long double value){return __builtin_isfinite(value);}
#undef isfinite
#define isfinite(value) _Generic((value),float:target_finite_f,double:target_finite_d,long double:target_finite_l)(value)
/* Explicit pure builtins remain usable with the freestanding application. */
#undef fabsf
#undef fabs
#define fabsf(value) __builtin_fabsf(value)
#define fabs(value) __builtin_fabs(value)
#endif

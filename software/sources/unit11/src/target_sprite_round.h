#ifndef TARGET_SPRITE_ROUND_H
#define TARGET_SPRITE_ROUND_H
/* The validated center is binary32 in [-64,512], and the pivot is an integer
 * in [0,64]. Keep its exact fractional part while translating the integer
 * part. Ties use the translated integer's parity, as round(center-pivot) does. */
static inline int target_sprite_round_shift_generic(float center,unsigned pivot)
{
    int integral=(int)center;
    float fraction=center-(float)integral;
    int n=integral-(int)pivot;
    if(fraction>.5f||(fraction==.5f&&(n&1)))++n;
    else if(fraction<-.5f||(fraction==-.5f&&(n&1)))--n;
    return n;
}
static inline int target_sprite_round_shift(float center,unsigned pivot)
{
#if defined(__riscv_flen) && __riscv_flen >= 32
    /* Translating by an even integer preserves ties-to-even parity. An explicit
     * RNE conversion also retains this raster policy under every caller frm. */
    if(!(pivot&1u)){
        int nearest;__asm__("fcvt.w.s %0,%1,rne":"=r"(nearest):"f"(center));
        return nearest-(int)pivot;
    }
#endif
    return target_sprite_round_shift_generic(center,pivot);
}
#endif

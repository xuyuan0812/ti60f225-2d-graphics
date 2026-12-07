#ifndef CAMPAIGN_MATH_PAIR_H
#define CAMPAIGN_MATH_PAIR_H
/* Exact native paired libm evaluation after explicit startup qualification.
 * Unsupported angles/rounding modes and generic host callers use scalar libm. */
void campaign_sincos_pair(float angle,float *cosine,float *sine);
#endif

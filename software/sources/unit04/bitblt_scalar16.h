#ifndef BITBLT_SCALAR16_H
#define BITBLT_SCALAR16_H
#include <stdint.h>
/* Explicit RGB565 scalar reference. Volatile halfword accesses prevent the
 * compiler replacing pixel operations with wide stores, memcpy or memset. */
static __attribute__((noinline)) void bitblt_scalar16_fill(
    volatile uint16_t *dest,unsigned stride,unsigned width,unsigned height,uint16_t color)
{
 for(unsigned row=0;row<height;row++){
  volatile uint16_t *line=dest+row*stride;
  for(unsigned col=0;col<width;col++)line[col]=color;
 }
}
static __attribute__((noinline)) void bitblt_scalar16_copy(
    volatile uint16_t *dest,unsigned dest_stride,const volatile uint16_t *source,
    unsigned source_stride,unsigned width,unsigned height)
{
 for(unsigned row=0;row<height;row++){
  volatile uint16_t *out=dest+row*dest_stride;
  const volatile uint16_t *in=source+row*source_stride;
  for(unsigned col=0;col<width;col++)out[col]=in[col];
 }
}
#endif

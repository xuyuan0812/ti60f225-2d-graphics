#ifndef ADVANCED_CPU_H
#define ADVANCED_CPU_H
#include <stddef.h>
#include <stdint.h>
typedef enum { ADV_COPY, ADV_KEY, ADV_ALPHA, ADV_KEY_ALPHA } AdvOp;
typedef enum { ADV_OK, ADV_NULL, ADV_MODE, ADV_GEOMETRY, ADV_ALIGNMENT, ADV_RANGE, ADV_OVERLAP } AdvRc;
/* G1 pure CPU primitive. Caller supplies valid backing allocations of count
 * pixels and exclusive CPU ownership; this is NOT a physical map/owner gate. */
uint16_t adv_blend565(uint16_t src, uint16_t dst, uint8_t alpha);
AdvRc adv_cpu_rect(uint16_t *dst,size_t dst_count,size_t dst_offset,size_t dst_stride,
 const uint16_t *src,size_t src_count,size_t src_offset,size_t src_stride,
 size_t width,size_t height,AdvOp op,uint16_t key,uint8_t alpha);
#endif

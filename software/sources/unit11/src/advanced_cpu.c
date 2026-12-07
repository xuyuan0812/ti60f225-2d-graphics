#include "advanced_cpu.h"
#include <stdint.h>
uint16_t adv_blend565(uint16_t s,uint16_t d,uint8_t a)
{
 uint32_t ia=255u-a;
 uint32_t r=(((s>>11)&31u)*a+((d>>11)&31u)*ia+127u)/255u;
 uint32_t g=(((s>>5)&63u)*a+((d>>5)&63u)*ia+127u)/255u;
 uint32_t b=((s&31u)*a+(d&31u)*ia+127u)/255u;
 return (uint16_t)((r<<11)|(g<<5)|b);
}
static AdvRc bounds(const void *p,size_t count,size_t off,size_t stride,
 size_t w,size_t h,uintptr_t *begin,size_t *bytes)
{
 size_t span;
 uintptr_t base=(uintptr_t)p;
 if(!p)return ADV_NULL;
 if(base%_Alignof(uint16_t))return ADV_ALIGNMENT;
 if(!w||!h||stride<w)return ADV_GEOMETRY;
 if(h-1>(SIZE_MAX-w)/stride)return ADV_RANGE;
 span=(h-1)*stride+w;
 if(off>count||span>count-off)return ADV_RANGE;
 if(off>SIZE_MAX/sizeof(uint16_t)||span>SIZE_MAX/sizeof(uint16_t))return ADV_RANGE;
 if(off*sizeof(uint16_t)>UINTPTR_MAX-base)return ADV_RANGE;
 *begin=base+off*sizeof(uint16_t);*bytes=span*sizeof(uint16_t);
 if(*bytes>UINTPTR_MAX-*begin)return ADV_RANGE;
 return ADV_OK;
}
AdvRc adv_cpu_rect(uint16_t *dst,size_t dc,size_t doff,size_t ds,
 const uint16_t *src,size_t sc,size_t soff,size_t ss,
 size_t w,size_t h,AdvOp op,uint16_t key,uint8_t a)
{
 uintptr_t db,sb;size_t dn,sn;AdvRc rc;
 if(op<ADV_COPY||op>ADV_KEY_ALPHA)return ADV_MODE;
 rc=bounds(dst,dc,doff,ds,w,h,&db,&dn);if(rc)return rc;
 rc=bounds(src,sc,soff,ss,w,h,&sb,&sn);if(rc)return rc;
 if(db>=sb?(db-sb<sn):(sb-db<dn))return ADV_OVERLAP;
 /* All structural checks precede any pixel access/write. Bounding regions,
  * including row gaps, must not overlap, matching the RTL command contract. */
 for(size_t y=0;y<h;y++)for(size_t x=0;x<w;x++){
  uint16_t s=src[soff+y*ss+x];
  if((op==ADV_KEY||op==ADV_KEY_ALPHA)&&s==key)continue;
  size_t i=doff+y*ds+x;
  dst[i]=(op==ADV_ALPHA||op==ADV_KEY_ALPHA)?adv_blend565(s,dst[i],a):s;
 }
 return ADV_OK;
}

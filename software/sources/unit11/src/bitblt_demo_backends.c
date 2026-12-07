#include "bitblt_demo_backends.h"

#include <stddef.h>
#include <stdint.h>

#include "bitblt_driver.h"
#include <string.h>
#ifdef BLT_DEMO_CPU_METRICS
blt_demo_cpu_metrics_t blt_demo_cpu_metrics;
#define METRIC(expr) do { expr; } while (0)
#else
#define METRIC(expr) ((void)0)
#endif

static blt_demo_cpu_backend_t *damage_cpu;
static blt_demo_damage_sink_t damage_sink;
static void *damage_context;

static blt_result_t blt_demo_cpu_resolve(blt_demo_cpu_backend_t *cpu,
                                         uint32_t addr, uint16_t stride,
                                         uint16_t width, uint16_t height,
                                         blt_pixel_t **pixels)
{
    uint16_t i;

    METRIC(++blt_demo_cpu_metrics.resolves);
    if (cpu == NULL || pixels == NULL) {
        return BLT_ERR_NULL;
    }
    if (width == 0u || height == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    if (stride < width) {
        return BLT_ERR_STRIDE;
    }
    if ((addr & 1u) != 0u) {
        return BLT_ERR_ALIGNMENT;
    }

    for (i = 0u; i < cpu->region_count; ++i) {
        const blt_demo_cpu_region_t *region = &cpu->regions[i];
        uint64_t region_end = (uint64_t)region->base_addr +
                              (uint64_t)region->pixel_count *
                                  BLT_BYTES_PER_PIXEL;
        uint64_t required_pixels;
        uint64_t offset_pixels;

        if (addr < region->base_addr || (uint64_t)addr >= region_end) {
            continue;
        }
        offset_pixels = ((uint64_t)addr - region->base_addr) /
                        BLT_BYTES_PER_PIXEL;
        required_pixels = offset_pixels +
                          (uint64_t)(height - 1u) * stride + width;
        if (required_pixels > region->pixel_count) {
            return BLT_ERR_RANGE;
        }
        *pixels = region->pixels + (size_t)offset_pixels;
        if(cpu==damage_cpu&&damage_sink)
            damage_sink(damage_context,addr,stride,width,height);
        return BLT_OK;
    }
    return BLT_ERR_RANGE;
}

static blt_result_t blt_demo_cpu_fill(void *ctx, uint32_t dst_addr,
                                      uint16_t dst_stride, uint16_t width,
                                      uint16_t height, uint16_t color,
                                      uint32_t max_polls)
{
    blt_pixel_t *dst;
    blt_result_t result;

    (void)max_polls;
    result = blt_demo_cpu_resolve((blt_demo_cpu_backend_t *)ctx, dst_addr,
                                  dst_stride, width, height, &dst);
    if (result != BLT_OK) {
        return result;
    }
    METRIC(++blt_demo_cpu_metrics.fill_calls);
    METRIC(blt_demo_cpu_metrics.fill_pixels += (uint64_t)width*height);
    return blt_cpu_fill(dst, dst_stride, 0u, 0u, width, height, color);
}

static blt_result_t blt_demo_cpu_copy(void *ctx, uint32_t src_addr,
                                      uint16_t src_stride, uint32_t dst_addr,
                                      uint16_t dst_stride, uint16_t width,
                                      uint16_t height, uint32_t max_polls)
{
    blt_demo_cpu_backend_t *cpu = (blt_demo_cpu_backend_t *)ctx;
    blt_pixel_t *src;
    blt_pixel_t *dst;
    blt_result_t result;

    (void)max_polls;
    result = blt_demo_cpu_resolve(cpu, src_addr, src_stride, width, height,
                                  &src);
    if (result != BLT_OK) {
        return result;
    }
    result = blt_demo_cpu_resolve(cpu, dst_addr, dst_stride, width, height,
                                  &dst);
    if (result != BLT_OK) {
        return result;
    }
    return blt_cpu_copy(dst, dst_stride, src, src_stride, width, height);
}

blt_result_t blt_demo_cpu_backend_init(
    blt_demo_cpu_backend_t *cpu, const blt_demo_cpu_region_t *regions,
    uint16_t region_count, blt_demo_backend_t *backend)
{
    uint16_t i;

    if (cpu == NULL || regions == NULL || backend == NULL) {
        return BLT_ERR_NULL;
    }
    if (region_count == 0u) {
        return BLT_ERR_ZERO_DIM;
    }
    if (region_count > BLT_DEMO_CPU_MAX_REGIONS) {
        return BLT_ERR_GEOMETRY;
    }
    for (i = 0u; i < region_count; ++i) {
        if (regions[i].pixels == NULL) {
            return BLT_ERR_NULL;
        }
        if (regions[i].pixel_count == 0u) {
            return BLT_ERR_ZERO_DIM;
        }
        if ((regions[i].base_addr & 1u) != 0u) {
            return BLT_ERR_ALIGNMENT;
        }
    }

    for (i = 0u; i < region_count; ++i) {
        cpu->regions[i] = regions[i];
    }
    cpu->region_count = region_count;
    backend->fill = blt_demo_cpu_fill;
    backend->copy = blt_demo_cpu_copy;
    backend->ctx = cpu;
    return BLT_OK;
}

blt_result_t blt_demo_cpu_damage_sink(const blt_demo_backend_t *backend,
    blt_demo_damage_sink_t sink,void *context)
{
    if(!sink){damage_sink=NULL;damage_cpu=NULL;damage_context=NULL;return BLT_OK;}
    if(!backend)return BLT_ERR_NULL;
    if(backend->fill!=blt_demo_cpu_fill||backend->copy!=blt_demo_cpu_copy)
        return BLT_ERR_UNSUPPORTED;
    if(!backend->ctx)return BLT_ERR_NULL;
    damage_cpu=backend->ctx;damage_sink=sink;damage_context=context;return BLT_OK;
}

blt_result_t blt_demo_cpu_map_rect(const blt_demo_backend_t *backend,
    uint32_t address,uint16_t stride,uint16_t width,uint16_t height,
    blt_pixel_t **pixels)
{
    if(!backend||!pixels)return BLT_ERR_NULL;
    if(backend->fill!=blt_demo_cpu_fill||backend->copy!=blt_demo_cpu_copy)
        return BLT_ERR_UNSUPPORTED;
    return blt_demo_cpu_resolve((blt_demo_cpu_backend_t *)backend->ctx,
                               address,stride,width,height,pixels);
}

blt_result_t blt_demo_keyed_runs_init(blt_demo_keyed_runs_t *out,
    const blt_pixel_t *src,uint16_t width,uint16_t height,blt_pixel_t key)
{
    if(!out||!src)return BLT_ERR_NULL;
    if(!width||!height)return BLT_ERR_ZERO_DIM;
    if(width>64||height>64)return BLT_ERR_GEOMETRY;
    for(unsigned phase=0;phase<4;phase++)out->phase[phase]=NULL;
    unsigned used=0;
    for(unsigned y=0;y<height;y++){
        out->offset[y]=(uint16_t)used;
        const blt_pixel_t *row=src+y*width;
        for(unsigned x=0;x<width;){
            while(x<width&&row[x]==key)++x;
            if(x==width)break;
            out->spans[used++]=(uint8_t)x;
            while(x<width&&row[x]!=key)++x;
            out->spans[used++]=(uint8_t)x;
        }
    }
    out->offset[height]=(uint16_t)used;return BLT_OK;
}

/* Explicit immutable-source variant. Normal run descriptors always keep
 * phase pointers NULL and continue reading their caller's current pixels. */
blt_result_t blt_demo_keyed_packed_init(blt_demo_keyed_runs_t *out,
    const blt_pixel_t *src,uint16_t width,uint16_t height,blt_pixel_t key)
{
 blt_result_t rc=blt_demo_keyed_runs_init(out,src,width,height,key);
 if(rc!=BLT_OK)return rc;
 size_t bytes=(size_t)width*height*sizeof(*src),stride=(bytes+15u)&~(size_t)7u;
 uintptr_t begin=((uintptr_t)(void*)out+BLT_DEMO_KEYED_RUN_BYTES(width,height)+7u)&~(uintptr_t)7u;
 for(unsigned phase=0;phase<4;phase++){
  blt_pixel_t *pixels=(blt_pixel_t *)(void*)(begin+phase*stride+phase*2u);
  memcpy(pixels,src,bytes);out->phase[phase]=pixels;
 }
 return BLT_OK;
}

/* Source and destination have already been checked for overlap. Both are
   RGB565 arrays; keep every access naturally aligned on the RV32 target. */
static void copy_opaque(blt_pixel_t *d,const blt_pixel_t *s,unsigned n)
{
    typedef uint32_t pair_t __attribute__((__may_alias__));
    if(n&&((uintptr_t)d&3u)){*d++=*s++;--n;}
#if defined(__riscv_flen) && __riscv_flen >= 64
    typedef double quad_t __attribute__((__may_alias__));
    if(((uintptr_t)d&7u)&&n>=2&&((uintptr_t)s&3u)==0){
        *(pair_t *)(void *)d=*(const pair_t *)(const void *)s;
        d+=2;s+=2;n-=2;
    }
    if((((uintptr_t)d|(uintptr_t)s)&7u)==0){
        while(n>=4){
            *(quad_t *)(void *)d=*(const quad_t *)(const void *)s;
            d+=4;s+=4;n-=4;
        }
    }
#endif
    if(((uintptr_t)s&3u)==0){
        while(n>=2){
            *(pair_t *)(void *)d=*(const pair_t *)(const void *)s;
            d+=2;s+=2;n-=2;
        }
    }else{
        while(n>=2){
            *(pair_t *)(void *)d=(uint32_t)s[0]|((uint32_t)s[1]<<16);
            d+=2;s+=2;n-=2;
        }
    }
    if(n)*d=*s;
}

blt_result_t blt_demo_cpu_keyed_sprite_runs(const blt_demo_backend_t *backend,
    uint32_t dst_addr, uint16_t dst_stride,
    const blt_pixel_t *src, uint16_t src_width, uint16_t src_height,
    uint16_t src_x, uint16_t src_y, uint16_t width, uint16_t height,
    blt_pixel_t key,const blt_demo_keyed_runs_t *runs)
{
    blt_pixel_t *dst;
    uintptr_t src_start, dst_start;
    uint64_t src_bytes, dst_bytes;
    blt_result_t rc;
    if (backend == NULL) return BLT_ERR_NULL;
    /* Never reinterpret another backend's ctx, including tracing/fault spies. */
    if (backend->fill != blt_demo_cpu_fill || backend->copy != blt_demo_cpu_copy)
        return BLT_ERR_UNSUPPORTED;
    if (backend->ctx == NULL || src == NULL) return BLT_ERR_NULL;
    if (!src_width || !src_height || !width || !height) return BLT_ERR_ZERO_DIM;
    if ((uint32_t)src_x + width > src_width ||
        (uint32_t)src_y + height > src_height) return BLT_ERR_GEOMETRY;
    if(runs&&(src_width>64||src_height>64))return BLT_ERR_GEOMETRY;
    rc = blt_demo_cpu_resolve((blt_demo_cpu_backend_t *)backend->ctx,
                              dst_addr, dst_stride, width, height, &dst);
    if (rc != BLT_OK) return rc;
    /* Reject aliasing with the complete source object before writing. */
    src_start = (uintptr_t)(const void *)src;
    dst_start = (uintptr_t)(void *)dst;
    src_bytes = (uint64_t)src_width * src_height * BLT_BYTES_PER_PIXEL;
    dst_bytes = ((uint64_t)(height - 1u) * dst_stride + width) * BLT_BYTES_PER_PIXEL;
    if ((dst_start >= src_start && (uint64_t)(dst_start-src_start) < src_bytes) ||
        (src_start > dst_start && (uint64_t)(src_start-dst_start) < dst_bytes))
        return BLT_ERR_OVERLAP;
    METRIC(++blt_demo_cpu_metrics.keyed_calls);
    for (uint32_t row = 0; row < height; ++row) {
        const blt_pixel_t *s = src + ((uint32_t)src_y + row) * src_width + src_x;
        blt_pixel_t *d = dst + row * dst_stride;
        if(runs&&runs->phase[0]){
            unsigned offset=((unsigned)src_y+row)*src_width+src_x;
            unsigned phase=(unsigned)(((uintptr_t)(void*)d-(uintptr_t)(const void*)(runs->phase[0]+offset))&7u)/2u;
            s=runs->phase[phase]+offset;
        }
        if(runs){
            unsigned end=(unsigned)src_x+width;
            unsigned last=runs->offset[src_y+row+1];
            for(unsigned at=runs->offset[src_y+row];at<last;at+=2){
                unsigned l=runs->spans[at],r=runs->spans[at+1];
                if(l<src_x)l=src_x;
                if(r>end)r=end;
                if(l>=r)continue;
                copy_opaque(d+l-src_x,s+l-src_x,r-l);
                METRIC(blt_demo_cpu_metrics.keyed_pixels+=r-l);
            }
            continue;
        }
        for (uint32_t col = 0; col < width; ++col) {
            blt_pixel_t pixel = s[col];
            if (pixel != key) {
                d[col] = pixel;
                METRIC(++blt_demo_cpu_metrics.keyed_pixels);
            }
        }
    }
    return BLT_OK;
}

blt_result_t blt_demo_cpu_keyed_sprite(const blt_demo_backend_t *backend,
    uint32_t dst_addr,uint16_t dst_stride,const blt_pixel_t *src,
    uint16_t src_width,uint16_t src_height,uint16_t src_x,uint16_t src_y,
    uint16_t width,uint16_t height,blt_pixel_t key)
{
    return blt_demo_cpu_keyed_sprite_runs(backend,dst_addr,dst_stride,src,
        src_width,src_height,src_x,src_y,width,height,key,NULL);
}

static blt_result_t blt_demo_hardware_fill(void *ctx, uint32_t dst_addr,
                                           uint16_t dst_stride,
                                           uint16_t width, uint16_t height,
                                           uint16_t color,
                                           uint32_t max_polls)
{
    (void)ctx;
    return blt_driver_fill(dst_addr, dst_stride, width, height, color,
                           max_polls);
}

static blt_result_t blt_demo_hardware_copy(void *ctx, uint32_t src_addr,
                                           uint16_t src_stride,
                                           uint32_t dst_addr,
                                           uint16_t dst_stride,
                                           uint16_t width, uint16_t height,
                                           uint32_t max_polls)
{
    (void)ctx;
    return blt_driver_copy(src_addr, src_stride, dst_addr, dst_stride, width,
                           height, max_polls);
}

void blt_demo_hardware_backend_init(blt_demo_backend_t *backend)
{
    if (backend == NULL) {
        return;
    }
    backend->fill = blt_demo_hardware_fill;
    backend->copy = blt_demo_hardware_copy;
    backend->ctx = NULL;
}

static bool frame_reads_uncached;
__attribute__((section(".data"))) volatile uint32_t blt_overlay_opaque_enabled=1;
void blt_demo_cpu_frame_reads_uncached(bool enabled){frame_reads_uncached=enabled;}
/* Two ordered original Pillow paste layers, one RGB565 round trip.
 * No approximate alpha scaling or premultiplied reinterpretation here. */
/* Each lane holds a nonnegative blend sum <=255*255+127=65152.
   Adding1+floor(sum/256) stays <=65407, so no16-bit lane carry occurs.
   floor((sum+1+floor(sum/256))/256) is EXACT sum/255 on this domain. */
__attribute__((section(".data"))) volatile uint32_t blt_overlay_packed_enabled=1;
static const uint8_t overlay_expand5[32]={0,8,16,24,32,41,49,57,65,74,82,90,98,106,115,123,131,139,148,156,164,172,180,189,197,205,213,222,230,238,246,255};
static const uint8_t overlay_expand6[64]={0,4,8,12,16,20,24,28,32,36,40,44,48,52,56,60,64,68,72,76,80,85,89,93,97,101,105,109,113,117,121,125,129,133,137,141,145,149,153,157,161,165,170,174,178,182,186,190,194,198,202,206,210,214,218,222,226,230,234,238,242,246,250,255};
static inline uint32_t overlay_div255_rb(uint32_t value)
{
    return ((value+UINT32_C(0x00010001)+((value>>8)&UINT32_C(0x00ff00ff)))>>8)&UINT32_C(0x00ff00ff);
}

blt_result_t blt_demo_cpu_overlay2(const blt_demo_backend_t *backend,
    uint32_t dst_addr,uint16_t dst_stride,const uint8_t *rgba0,const uint8_t *rgba1,
    uint16_t src_width,uint16_t src_height,uint16_t src_x,uint16_t src_y,
    uint16_t width,uint16_t height)
{
    blt_pixel_t *dst;blt_result_t rc;
    if(!backend)return BLT_ERR_NULL;
    if(backend->fill!=blt_demo_cpu_fill||backend->copy!=blt_demo_cpu_copy)
        return BLT_ERR_UNSUPPORTED;
    if(!backend->ctx)return BLT_ERR_NULL;
    if(!src_width||!src_height||!width||!height)return BLT_ERR_ZERO_DIM;
    if(src_width>17||src_height>17||
       (uint32_t)src_x+width>src_width||(uint32_t)src_y+height>src_height)
        return BLT_ERR_GEOMETRY;
    rc=blt_demo_cpu_resolve((blt_demo_cpu_backend_t *)backend->ctx,
                           dst_addr,dst_stride,width,height,&dst);
    if(rc!=BLT_OK)return rc;
    const uint8_t *layers[2]={rgba0,rgba1};
    uint64_t src_bytes=(uint64_t)src_width*src_height*4;
    uint64_t dst_bytes=((uint64_t)(height-1)*dst_stride+width)*BLT_BYTES_PER_PIXEL;
    uintptr_t dp=(uintptr_t)(void *)dst;
    for(unsigned layer=0;layer<2;layer++)if(layers[layer]){
        uintptr_t sp=(uintptr_t)(const void *)layers[layer];
        if((dp>=sp&&(uint64_t)(dp-sp)<src_bytes)||
           (sp>dp&&(uint64_t)(sp-dp)<dst_bytes))return BLT_ERR_OVERLAP;
    }
    const volatile blt_pixel_t *read=dst;
#if defined(__riscv)
    if(frame_reads_uncached&&(uintptr_t)dst==dst_addr&&
       ((dst_addr>=UINT32_C(0x01100040)&&(uint64_t)dst_addr+dst_bytes<=UINT32_C(0x01196040))||
        (dst_addr>=UINT32_C(0x01900040)&&(uint64_t)dst_addr+dst_bytes<=UINT32_C(0x01996040))))
        read=(const volatile blt_pixel_t *)(uintptr_t)(dst_addr|UINT32_C(0x80000000));
#endif
    METRIC(++blt_demo_cpu_metrics.overlay_calls);
    const bool opaque_fast=blt_overlay_opaque_enabled!=0;
    const bool packed_fast=blt_overlay_packed_enabled!=0;
    for(unsigned row=0;row<height;row++)for(unsigned col=0;col<width;col++){
        unsigned si=(((unsigned)src_y+row)*src_width+src_x+col)*4;
        if((!rgba0||!rgba0[si+3])&&(!rgba1||!rgba1[si+3]))continue;
        const uint8_t *opaque=NULL;unsigned first_layer=0;
        if(opaque_fast){
            if(rgba1&&rgba1[si+3]==255){opaque=rgba1+si;first_layer=2;}
            else if(rgba0&&rgba0[si+3]==255){opaque=rgba0+si;first_layer=1;}
        }
        if(packed_fast){
            uint32_t rb;unsigned g;
            if(opaque){rb=(uint32_t)opaque[0]|((uint32_t)opaque[2]<<16);g=opaque[1];}
            else{
                uint16_t old=read[row*dst_stride+col];
                rb=(uint32_t)overlay_expand5[old>>11]|((uint32_t)overlay_expand5[old&31u]<<16);
                g=overlay_expand6[(old>>5)&63u];
            }
            for(unsigned layer=first_layer;layer<2;layer++)if(layers[layer]){
                const uint8_t *p=layers[layer]+si;unsigned a=p[3],inverse=255u-a;
                uint32_t source=(uint32_t)p[0]|((uint32_t)p[2]<<16);
                rb=overlay_div255_rb(a*source+inverse*rb+UINT32_C(0x007f007f));
                g=(a*p[1]+inverse*g+127u)/255u;
            }
            dst[row*dst_stride+col]=(uint16_t)(((rb&255u)>>3)<<11|(g>>2)<<5|((rb>>19)&31u));
        }else{
        unsigned c[3];
        if(opaque){
            /* At alpha255 the original RGB888 blend equals this source
               exactly. A later opaque layer also hides the earlier layer. */
            c[0]=opaque[0];c[1]=opaque[1];c[2]=opaque[2];
        }else{
            uint16_t old=read[row*dst_stride+col];
            c[0]=(old>>11)*255u/31u;c[1]=((old>>5)&63u)*255u/63u;c[2]=(old&31u)*255u/31u;
        }
        for(unsigned layer=first_layer;layer<2;layer++)if(layers[layer]){
            const uint8_t *p=layers[layer]+si;unsigned a=p[3];
            for(unsigned k=0;k<3;k++)c[k]=(a*p[k]+(255u-a)*c[k]+127u)/255u;
        }
        dst[row*dst_stride+col]=(uint16_t)((c[0]>>3)<<11|(c[1]>>2)<<5|(c[2]>>3));
        }
        METRIC(++blt_demo_cpu_metrics.overlay_pixels);
    }
    return BLT_OK;
}

blt_result_t blt_demo_cpu_resolve_write(blt_demo_cpu_backend_t *cpu,uint32_t address,
 uint16_t stride,uint16_t width,uint16_t height,blt_pixel_t **pixels)
{
 blt_result_t rc=blt_demo_cpu_resolve(cpu,address,stride,width,height,pixels);
 if(rc==BLT_OK&&damage_cpu==cpu&&damage_sink)damage_sink(damage_context,address,stride,width,height);
 return rc;
}

#include "bitblt_job_queue.inc"

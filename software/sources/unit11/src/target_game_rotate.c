#include "target_global_alpha.h"
/* Nearest-neighbor sprite rotation with expanded output bounds.
 * The renderer applies the shared viewport and pivot rounding rules. */
#include "target_game_sprite.h"
#include "target_game_rotated_pool.h"
#include <math.h>
#include <stdlib.h>
#define SIDE 48
#define PI 3.14159265358979323846264338327950288
#define ROTATION_CACHE 1024u
#define ROTATION_WAYS 4u
#define CACHE_SIDE 24u
typedef struct {const target_game_sprite_t *source;uint32_t low,high;uint16_t width,height;} RotationKey;
typedef struct {
    RotationKey keys[ROTATION_CACHE];
    uint8_t runs_valid[ROTATION_CACHE];
    uint64_t queued_epoch[ROTATION_CACHE];
    uint8_t next[ROTATION_CACHE/ROTATION_WAYS];
} RotationMetadata;
static RotationMetadata *rotation_metadata;
static unsigned char *rotation_runs;
#define RUN_SLOT_BYTES BLT_DEMO_KEYED_RUN_BYTES(CACHE_SIDE,CACHE_SIDE)
static blt_demo_keyed_runs_t *run_slot(unsigned i)
{return rotation_runs?(blt_demo_keyed_runs_t *)(void *)(rotation_runs+i*RUN_SLOT_BYTES):NULL;}
static uint16_t (*rotation_pixels)[CACHE_SIDE*CACHE_SIDE];
static int rotation_allocation_attempted;
volatile uint32_t target_rotation_cache_hits,target_rotation_cache_misses;
volatile uint64_t target_rotation_build_ticks,target_rotation_barrier_ticks;
#ifdef __riscv
#define ROT_NOW() demo9_ticks()
#else
#define ROT_NOW() UINT64_C(0)
#endif
static blt_result_t draw_cached(const blt_demo_backend_t *cpu,uint32_t frame,
    unsigned slot,float x,float y)
{
    const RotationKey *k=&rotation_metadata->keys[slot];
    if(rotation_runs&&!rotation_metadata->runs_valid[slot]&&!blt_demo_queue_backend(cpu)){
        blt_result_t rc=blt_demo_keyed_runs_init(run_slot(slot),rotation_pixels[slot],k->width,k->height,0xf81f);
        if(rc!=BLT_OK)return rc;
        rotation_metadata->runs_valid[slot]=1;
    }
    target_game_sprite_t cached={rotation_pixels[slot],k->width,k->height,k->width/2,k->height/2};
    blt_result_t rc=target_game_sprite_owned(cpu,frame,&cached,x,y,rotation_metadata->runs_valid[slot]?run_slot(slot):NULL);
    if(rc==BLT_OK)rotation_metadata->queued_epoch[slot]=blt_demo_queue_source_epoch(cpu);
    return rc;
}
#include "target_decimal15.h"
#include "target_affine_sprite.inc"
static __attribute__((noinline)) blt_result_t software_rotate(
    const blt_demo_backend_t *cpu,uint32_t frame,const target_game_sprite_t *s,
    float x,float y,double degrees,int cacheable)
{
    _Alignas(8) uint16_t stack_pixels[SIDE*SIDE];
    uint16_t *pixels=stack_pixels;
    int w,h;double a,b,d,e,c,f;
    if(cacheable&&!rotation_allocation_attempted){
        rotation_allocation_attempted=1;
        rotation_metadata=calloc(1,sizeof(*rotation_metadata));
        if(rotation_metadata)rotation_pixels=malloc(ROTATION_CACHE*sizeof(*rotation_pixels));
        if(rotation_pixels)rotation_runs=malloc(ROTATION_CACHE*RUN_SLOT_BYTES);
    }
    cacheable=cacheable&&rotation_pixels;
    union {double d;uint64_t u;} key={.d=degrees};
    uint32_t mixed=(uint32_t)key.u^(uint32_t)(key.u>>32)^((uint32_t)(uintptr_t)s>>2);
    mixed^=mixed>>16;mixed*=UINT32_C(0x7feb352d);mixed^=mixed>>15;
    mixed*=UINT32_C(0x846ca68b);mixed^=mixed>>16;
    unsigned set=mixed&(ROTATION_CACHE/ROTATION_WAYS-1);
    if(cacheable){
        for(unsigned i=set*ROTATION_WAYS;i<(set+1)*ROTATION_WAYS;i++){
            RotationKey *k=&rotation_metadata->keys[i];
            if(k->source==s&&k->low==(uint32_t)key.u&&k->high==(uint32_t)(key.u>>32)){
                ++target_rotation_cache_hits;
                return draw_cached(cpu,frame,i,x,y);
            }
        }
        ++target_rotation_cache_misses;
    }
    uint64_t build_began=ROT_NOW(),barrier_elapsed=0;
    degrees=fmod(degrees,360.0);if(degrees<0)degrees+=360.0;
    if(degrees==0)return target_game_sprite(cpu,frame,s,x,y);
    unsigned slot=0;
    if(cacheable){
        slot=set*ROTATION_WAYS+(rotation_metadata->next[set]++&(ROTATION_WAYS-1));
        uint64_t epoch=blt_demo_queue_source_epoch(cpu);
        if(epoch&&rotation_metadata->queued_epoch[slot]==epoch)for(unsigned i=set*ROTATION_WAYS;i<(set+1)*ROTATION_WAYS;i++)
            if(rotation_metadata->queued_epoch[i]!=epoch){slot=i;break;}
        uint64_t barrier_began=ROT_NOW();
        blt_result_t rc=BLT_OK;
        if(epoch&&rotation_metadata->queued_epoch[slot]==epoch)
            rc=blt_demo_queue_source_barrier(cpu,rotation_pixels[slot],sizeof rotation_pixels[slot]);
        barrier_elapsed=ROT_NOW()-barrier_began;target_rotation_barrier_ticks+=barrier_elapsed;
        if(rc!=BLT_OK)return rc;
        rotation_metadata->keys[slot].source=NULL;rotation_metadata->runs_valid[slot]=0;
        pixels=rotation_pixels[slot];
    }
    const uint16_t *source_pixels=s->pixels;
    w=s->width;h=s->height;
    if(degrees==90||degrees==180||degrees==270){
        for(int row=0;row<h;row++)for(int col=0;col<w;col++){
            int sx,sy;
            if(degrees==90){sx=w-1-row;sy=col;}
            else if(degrees==180){sx=w-1-col;sy=h-1-row;}
            else{sx=row;sy=h-1-col;}
            pixels[row*w+col]=source_pixels[sy*w+sx];
        }
    }else{
        double rad=-degrees*(PI/180.0),cx=w/2.0,cy=h/2.0;
        double cosine=cos(rad),sine=sin(rad);
        a=decimal15(cosine);b=decimal15(sine);
        d=decimal15(-sine);e=a;
        c=a*(-cx)+b*(-cy)+cx;f=d*(-cx)+e*(-cy)+cy;
        double minx=1e9,maxx=-1e9,miny=1e9,maxy=-1e9;
        for(int k=0;k<4;k++){
            double px=(k==1||k==2)?w:0,py=(k>=2)?h:0;
            double tx=a*px+b*py+c,ty=d*px+e*py+f;
            if(tx<minx)minx=tx;
            if(tx>maxx)maxx=tx;
            if(ty<miny)miny=ty;
            if(ty>maxy)maxy=ty;
        }
        int nw=(int)(ceil(maxx)-floor(minx)),nh=(int)(ceil(maxy)-floor(miny));
        if(nw<=0||nh<=0||nw>SIDE||nh>SIDE||(nw&1)||(nh&1))
            return BLT_ERR_UNSUPPORTED;
        if(cacheable&&(nw>(int)CACHE_SIDE||nh>(int)CACHE_SIDE)){cacheable=0;pixels=stack_pixels;}
        double dx=-(nw-w)/2.0,dy=-(nh-h)/2.0;
        c=a*dx+b*dy+c;f=d*dx+e*dy+f;
        /* Pillow11.1 selects 16.16 nearest sampling for these small affine
         * bounds. Quantize coefficients AND half-pixel origin once, not
         * floating-floor each sample. Negative coordinates are out-of-bounds. */
        int32_t qa=(int32_t)floor(a*65536.0+0.5);
        int32_t qb=(int32_t)floor(b*65536.0+0.5);
        int32_t qd=(int32_t)floor(d*65536.0+0.5);
        int32_t qe=(int32_t)floor(e*65536.0+0.5);
        int32_t qc=(int32_t)floor((c+a*0.5+b*0.5)*65536.0+0.5);
        int32_t qf=(int32_t)floor((f+d*0.5+e*0.5)*65536.0+0.5);
        typedef uint32_t pixel_pair __attribute__((__may_alias__));
        uint32_t limit_x=(uint32_t)w<<16,limit_y=(uint32_t)h<<16;
        for(int row=0;row<nh;row++){
            int32_t sx=qc+qb*row,sy=qf+qe*row;
            for(int col=0;col<nw;col+=2){
                uint32_t first=0xf81f,second=0xf81f;
                if((uint32_t)sx<limit_x&&(uint32_t)sy<limit_y)
                    first=source_pixels[((uint32_t)sy>>16)*w+((uint32_t)sx>>16)];
                sx+=qa;sy+=qd;
                if((uint32_t)sx<limit_x&&(uint32_t)sy<limit_y)
                    second=source_pixels[((uint32_t)sy>>16)*w+((uint32_t)sx>>16)];
                sx+=qa;sy+=qd;
                *(pixel_pair *)(void *)(pixels+row*nw+col)=first|(second<<16);
            }
        }
        w=nw;h=nh;
    }
    target_rotation_build_ticks+=ROT_NOW()-build_began-barrier_elapsed;
    target_game_sprite_t rotated={pixels,(uint16_t)w,(uint16_t)h,
                                 (uint16_t)(w/2),(uint16_t)(h/2)};
    if(cacheable&&w<=(int)CACHE_SIDE&&h<=(int)CACHE_SIDE){
        rotation_metadata->keys[slot]=(RotationKey){s,(uint32_t)key.u,(uint32_t)(key.u>>32),(uint16_t)w,(uint16_t)h};
        return draw_cached(cpu,frame,slot,x,y);
    }
    return target_game_sprite(cpu,frame,&rotated,x,y);
}

static __attribute__((noinline)) blt_result_t sprite_rotated(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,double degrees,const float *vector_angle,unsigned native_slot)
{
    if(!cpu||!s||!s->pixels)return BLT_ERR_NULL;
    if(!s->width||s->width!=s->height||s->width>32||
       (s->width&1)||s->pivot_x!=s->width/2||s->pivot_y!=s->height/2)
        return BLT_ERR_UNSUPPORTED;
    if(!isfinite(degrees))return BLT_ERR_UNSUPPORTED;
    /* Only these immutable 16px ROM assets are cacheable. Arbitrary/mutable
       caller sprites retain the original sampling path and lifetime rules. */
    int cacheable=s->width==16&&(s==&target_bullet_teardrop_art||
        s==&target_bullet_needle_art||s==&target_shot_chevron_art);
    if(cacheable&&target_game_sprite_alpha_value()==255&&blt_demo_queue_affine_backend(cpu)){
        blt_result_t rc=draw_affine_sprite(cpu,frame,s,x,y,degrees,vector_angle,native_slot);
        if(rc!=BLT_ERR_UNSUPPORTED)return rc;
    }
    return software_rotate(cpu,frame,s,x,y,degrees,cacheable);
}
blt_result_t target_game_sprite_rotated(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,double degrees)
{return sprite_rotated(cpu,frame,s,x,y,degrees,NULL,AFFINE_CACHE);}
blt_result_t target_game_sprite_rotated_bullet(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *s,float x,float y,float angle,unsigned slot)
{return sprite_rotated(cpu,frame,s,x,y,-90.0-(double)angle*(180.0/PI),&angle,slot);}

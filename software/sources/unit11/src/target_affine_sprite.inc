/* Exact existing rotation geometry, without materializing its RGB565 pixels.
 * Only immutable16px ROM assets enter this path. */
/* Keep the same1024 hash sets, with room for a dense frame's live geometry.
 * Entries use DDR heap memory; FPGA RAM resources and exact angles are unchanged. */
#define AFFINE_CACHE 16384u
#define AFFINE_WAYS 16u
typedef struct {
    uint64_t keys[AFFINE_CACHE];
    blt_demo_model_geometry_t transforms[AFFINE_CACHE+65536u];
    uint64_t pinned_epoch[AFFINE_CACHE];
    uint32_t valid[AFFINE_CACHE/32];
    uint8_t next[AFFINE_CACHE/AFFINE_WAYS];
    /* Exact immutable geometry width runs; keep random CPU reads out of the
       2MiB GPU geometry table. Appended fields retain all prior offsets. */
    uint16_t pixel_width_end[128];
    uint8_t pixel_width_value[128];
    uint8_t pixel_width_coarse[256];
    unsigned pixel_width_runs;
} AffineCache;
static AffineCache *affine_cache;
static bool affine_allocation_attempted;
volatile uint32_t target_affine_cache_hits,target_affine_cache_misses;
#include "target_sprite_round.h"
#include "target_trig_pair.h"
#include "target_vector_slots.h"
#include "target_vector_geometry.h"
#include "target_pixel_table.h"
volatile uint32_t target_affine_pixel_enabled=1,target_affine_pixel_ready;
volatile uint32_t target_affine_pixel_hits,target_affine_pixel_fallbacks;
volatile uint32_t target_affine_vector_enabled=1;
volatile uint32_t target_affine_vector_hits,target_affine_vector_fallbacks;
/* Low half is private to native slots when enabled; generic rotations use the
 * high half. Startup-only switch0 retains the original full-table control. */
volatile uint32_t target_affine_slot_enabled=1;
volatile uint32_t target_affine_mixed_enabled=1;
volatile uint32_t target_affine_mixed_calls,target_affine_mixed_items;
volatile uint32_t target_rotated_fused_calls,target_rotated_fused_models;
/* Only bounded, finite16px geometry reaches these conversions. Explicit
 * directed rounding gives the same integers as floor/ceil followed by a cast,
 * without ten libm calls per new angle. The caller's frm is unchanged. */
static inline int32_t affine_floor_i32(double value)
{
#if defined(__riscv_flen) && __riscv_flen >= 64
    int32_t result;__asm__("fcvt.w.d %0,%1,rdn":"=r"(result):"f"(value));return result;
#else
    return (int32_t)floor(value);
#endif
}
static inline int32_t affine_ceil_i32(double value)
{
#if defined(__riscv_flen) && __riscv_flen >= 64
    int32_t result;__asm__("fcvt.w.d %0,%1,rup":"=r"(result):"f"(value));return result;
#else
    return (int32_t)ceil(value);
#endif
}
static __attribute__((noinline)) blt_result_t affine_parameters(double degrees,blt_demo_affine_t *out)
{
    degrees=fmod(degrees,360.0);if(degrees<0)degrees+=360.0;
    out->width=out->height=16;
    if(degrees==0){*out=(blt_demo_affine_t){{65536,0,0,0,65536,0},16,16};return BLT_OK;}
    if(degrees==90){*out=(blt_demo_affine_t){{0,-65536,15*65536,65536,0,0},16,16};return BLT_OK;}
    if(degrees==180){*out=(blt_demo_affine_t){{-65536,0,15*65536,0,-65536,15*65536},16,16};return BLT_OK;}
    if(degrees==270){*out=(blt_demo_affine_t){{0,65536,0,-65536,0,15*65536},16,16};return BLT_OK;}
    double rad=-degrees*(PI/180.0),cosine,sine;target_trig_pair(rad,&cosine,&sine);
    double a=decimal15(cosine),b=decimal15(sine);
    double d=decimal15(-sine),e=a;
    double c=a*(-8.0)+b*(-8.0)+8.0,f=d*(-8.0)+e*(-8.0)+8.0;
    double x0=a<0?16:0,x1=b<0?16:0,y0=d<0?16:0,y1=e<0?16:0;
    double minx=a*x0+b*x1+c,maxx=a*(16-x0)+b*(16-x1)+c;
    double miny=d*y0+e*y1+f,maxy=d*(16-y0)+e*(16-y1)+f;
    int nw=affine_ceil_i32(maxx)-affine_floor_i32(minx),nh=affine_ceil_i32(maxy)-affine_floor_i32(miny);
    if(nw<=0||nh<=0||nw>SIDE||nh>SIDE||(nw&1)||(nh&1))return BLT_ERR_UNSUPPORTED;
    double dx=-(nw-16)/2.0,dy=-(nh-16)/2.0;
    c=a*dx+b*dy+c;f=d*dx+e*dy+f;
    out->q[0]=affine_floor_i32(a*65536.0+.5);out->q[1]=affine_floor_i32(b*65536.0+.5);
    out->q[2]=affine_floor_i32((c+a*.5+b*.5)*65536.0+.5);
    out->q[3]=affine_floor_i32(d*65536.0+.5);out->q[4]=affine_floor_i32(e*65536.0+.5);
    out->q[5]=affine_floor_i32((f+d*.5+e*.5)*65536.0+.5);
    out->width=(uint16_t)nw;out->height=(uint16_t)nh;return BLT_OK;
}
static __attribute__((noinline)) blt_result_t draw_affine_sprite(const blt_demo_backend_t *cpu,uint32_t frame,
    const target_game_sprite_t *sprite,float x,float y,double degrees,const float *vector_angle,unsigned native_slot)
{
    if(!blt_demo_queue_affine_backend(cpu)||((uintptr_t)sprite->pixels&3u))return BLT_ERR_UNSUPPORTED;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return BLT_OK;
    if(!affine_allocation_attempted){
        affine_allocation_attempted=true;
        void *allocation=calloc(1,sizeof(*affine_cache)+63u);
        if(allocation){
            affine_cache=(AffineCache *)(void *)(((uintptr_t)allocation+63u)&~(uintptr_t)63u);
            target_affine_pixel_ready=target_pixel_prepare(&affine_cache->transforms[AFFINE_CACHE],affine_cache->pixel_width_end,affine_cache->pixel_width_value,affine_cache->pixel_width_coarse,&affine_cache->pixel_width_runs);
        }
    }
    if(!affine_cache)return BLT_ERR_UNSUPPORTED;
    union {double value;uint64_t bits;} key={.value=degrees};
    unsigned enabled=target_affine_slot_enabled,set=0,slot=AFFINE_CACHE;bool direct=false;
    if(enabled&&native_slot<TARGET_BULLET_GEOMETRY_SLOTS){
#if defined(__riscv_flen) && __riscv_flen >= 64
        unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));direct=mode==0;
#elif !defined(__riscv)
        direct=fegetround()==FE_TONEAREST;
#endif
    }
    if(direct)slot=native_slot;
    else{
        uint32_t mixed=(uint32_t)key.bits^(uint32_t)(key.bits>>32);mixed^=mixed>>16;
        mixed*=UINT32_C(0x7feb352d);mixed^=mixed>>15;
        unsigned groups=AFFINE_CACHE/AFFINE_WAYS;if(enabled){groups/=2;set=groups;}
        set+=mixed&(groups-1);
        for(unsigned i=set*AFFINE_WAYS;i<(set+1)*AFFINE_WAYS;i++)
            if((affine_cache->valid[i/32]&(UINT32_C(1)<<(i%32)))&&affine_cache->keys[i]==key.bits){slot=i;break;}
    }
    bool missing=slot==AFFINE_CACHE;
    if(direct)missing=!(affine_cache->valid[slot/32]&(UINT32_C(1)<<(slot%32)))||affine_cache->keys[slot]!=key.bits;
    if(missing){
        uint64_t epoch=blt_demo_queue_source_epoch(cpu);
        if(direct){
            if(epoch&&affine_cache->pinned_epoch[slot]==epoch){
                blt_result_t barrier=blt_demo_queue_source_barrier(cpu,&affine_cache->transforms[slot],32);
                if(barrier!=BLT_OK)return barrier;
            }
        }else{
        unsigned next=affine_cache->next[set]++&(AFFINE_WAYS-1);
        for(unsigned n=0;n<AFFINE_WAYS;n++){
            unsigned candidate=set*AFFINE_WAYS+((next+n)&(AFFINE_WAYS-1));
            if(!epoch||affine_cache->pinned_epoch[candidate]!=epoch){slot=candidate;break;}
        }
        if(slot==AFFINE_CACHE){
            slot=set*AFFINE_WAYS+next;
            blt_result_t barrier=blt_demo_queue_source_barrier(cpu,&affine_cache->transforms[slot],32);
            if(barrier!=BLT_OK)return barrier;
        }
        }
        blt_result_t rc;double cosine,sine;
        if(vector_angle&&target_affine_vector_enabled&&
           rb_vector_cached_coefficients(*vector_angle,&cosine,&sine)&&
           target_vector_geometry(*vector_angle,cosine,sine,&affine_cache->transforms[slot].affine)){
            ++target_affine_vector_hits;rc=BLT_OK;
        }else{
            if(vector_angle)++target_affine_vector_fallbacks;
            rc=affine_parameters(degrees,&affine_cache->transforms[slot].affine);
        }
        if(rc!=BLT_OK){affine_cache->valid[slot/32]&=~(UINT32_C(1)<<(slot%32));return rc;}
        affine_cache->keys[slot]=key.bits;affine_cache->valid[slot/32]|=UINT32_C(1)<<(slot%32);++target_affine_cache_misses;
    }else ++target_affine_cache_hits;
    const blt_demo_affine_t *value=&affine_cache->transforms[slot].affine;
    if(target_game_bullet_size_sink)target_game_bullet_size_model(x,y,value->width,value->height);
    if(blt_demo_queue_model_backend(cpu)){
        blt_result_t rc=blt_demo_queue_model(cpu,frame,sprite->pixels,&affine_cache->transforms[slot],x,y);
        if(rc==BLT_OK)affine_cache->pinned_epoch[slot]=blt_demo_queue_source_epoch(cpu);
        return rc;
    }
    int left=target_sprite_round_shift(x,value->width/2),top=target_sprite_round_shift(y,value->height/2);
    int l=left<0?0:left,t=top<0?0:top,r=left+value->width,b=top+value->height;
    if(r>384)r=384;
    if(b>448)b=448;
    if(l>=r||t>=b)return BLT_OK;
    int sx=l-left,sy=t-top;
    return blt_demo_queue_affine_clipped(cpu,frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128)),640,sprite->pixels,value,
        (uint16_t)sx,(uint16_t)sy,(uint16_t)(r-l),(uint16_t)(b-t),0);
}
static blt_result_t affine_mixed_finish(blt_demo_model_span_t *span,unsigned *count)
{
    if(!span->items)return BLT_OK;
    blt_result_t rc=blt_demo_queue_model_mixed_commit(span,*count);*count=0;return rc;
}
/* The renderer supplies a consecutive painter-ordered run of immutable ROM
 * art and private native slots. An unsupported item is left to the original
 * scalar/marker caller after all preceding descriptors have been committed. */
__attribute__((noinline,optimize("O3"))) blt_result_t target_game_rotated_models(
    const blt_demo_backend_t *cpu,uint32_t frame,const target_game_rotated_model_t *models,
    unsigned count,unsigned *consumed)
{
    *consumed=0;
    if(!target_affine_mixed_enabled||!target_affine_slot_enabled||!blt_demo_queue_model_backend(cpu))return BLT_ERR_UNSUPPORTED;
#if defined(__riscv_flen) && __riscv_flen >= 64
    unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));if(mode)return BLT_ERR_UNSUPPORTED;
#elif !defined(__riscv)
    if(fegetround()!=FE_TONEAREST)return BLT_ERR_UNSUPPORTED;
#else
    return BLT_ERR_UNSUPPORTED;
#endif
    if(!affine_allocation_attempted){
        affine_allocation_attempted=true;
        void *allocation=calloc(1,sizeof(*affine_cache)+63u);
        if(allocation){
            affine_cache=(AffineCache *)(void *)(((uintptr_t)allocation+63u)&~(uintptr_t)63u);
            target_affine_pixel_ready=target_pixel_prepare(&affine_cache->transforms[AFFINE_CACHE],affine_cache->pixel_width_end,affine_cache->pixel_width_value,affine_cache->pixel_width_coarse,&affine_cache->pixel_width_runs);
        }
    }
    if(!affine_cache)return BLT_ERR_UNSUPPORTED;
    const blt_pixel_t *sources[3]={target_bullet_needle_art.pixels,target_bullet_teardrop_art.pixels,target_shot_chevron_art.pixels};
    blt_demo_model_span_t span={0};unsigned pending=0;++target_affine_mixed_calls;
    unsigned hits=0,misses=0,vector_hits=0,vector_fallbacks=0,items=0;
    unsigned vector_enabled=target_affine_vector_enabled;
    unsigned pixel_enabled=target_affine_pixel_enabled&&target_affine_pixel_ready;
    unsigned pixel_hits=0,pixel_fallbacks=0;
    blt_result_t result=BLT_OK;
    for(unsigned i=0;i<count;i++){
        const target_game_rotated_model_t *m=&models[i];unsigned slot=m->slot;
        if(!(m->x>=-64.0f&&m->x<=448.0f&&m->y>=-64.0f&&m->y<=512.0f)){*consumed=i+1;continue;}
        unsigned pixel_index;
        bool immutable=pixel_enabled&&target_pixel_index(m->angle,m->art,&pixel_index);
        blt_demo_model_geometry_t *geometry;
        if(immutable){
            geometry=&affine_cache->transforms[AFFINE_CACHE+pixel_index];++pixel_hits;
        }else{
        if(pixel_enabled)++pixel_fallbacks;
        union {double d;uint64_t u;} key={.d=-90.0-(double)m->angle*(180.0/PI)};
        uint32_t mask=UINT32_C(1)<<(slot%32);
        bool was_valid=(affine_cache->valid[slot/32]&mask)!=0;
        bool missing=!was_valid||affine_cache->keys[slot]!=key.u;
        geometry=&affine_cache->transforms[slot];
        if(missing){
            uint64_t epoch=span.items?span.epoch:blt_demo_queue_source_epoch(cpu);
            if(epoch&&affine_cache->pinned_epoch[slot]==epoch){
                result=affine_mixed_finish(&span,&pending);if(result!=BLT_OK)goto done;
                result=blt_demo_queue_source_barrier(cpu,geometry,32);if(result!=BLT_OK)goto done;
            }
            double c,s;blt_result_t rc;
            if(vector_enabled&&rb_vector_cached_coefficients(m->angle,&c,&s)&&
               target_vector_geometry(m->angle,c,s,&geometry->affine)){
                ++vector_hits;rc=BLT_OK;
            }else{
                ++vector_fallbacks;rc=affine_parameters(key.d,&geometry->affine);
            }
            if(rc!=BLT_OK){
                affine_cache->valid[slot/32]&=~(UINT32_C(1)<<(slot%32));
                result=affine_mixed_finish(&span,&pending);
                if(result==BLT_OK)result=rc;goto done;
            }
            affine_cache->keys[slot]=key.u;
            if(!was_valid)affine_cache->valid[slot/32]|=mask;
            ++misses;
        }else ++hits;
        }
        if(!span.items){
            result=blt_demo_queue_model_mixed_span(cpu,frame,sources,3,
                affine_cache->transforms,sizeof(affine_cache->transforms),&span);
            if(result!=BLT_OK)goto done;
        }
        if(target_game_bullet_size_sink){
        if(immutable){
            unsigned width=target_pixel_width(pixel_index,affine_cache->pixel_width_end,
                affine_cache->pixel_width_value,affine_cache->pixel_width_runs,affine_cache->pixel_width_coarse);
            target_game_bullet_size_model(m->x,m->y,width,width);
        }else target_game_bullet_size_model(m->x,m->y,geometry->affine.width,geometry->affine.height);
        }
        span.items[pending++]=(blt_demo_model_t){m->x,m->y,sources[m->art],geometry};
        /* Protect both unpublished descriptors and queued reads. A later
         * same-slot overwrite first commits this span, then uses the barrier. */
        if(!immutable)affine_cache->pinned_epoch[slot]=span.epoch;
        ++items;*consumed=i+1;
        if(pending==span.capacity){result=affine_mixed_finish(&span,&pending);if(result!=BLT_OK)goto done;}
    }
    result=affine_mixed_finish(&span,&pending);
done:
    /* Counters are observed after capture. Sum the same completed operations
     * once per batch instead of issuing partial DDR writes for every sprite. */
    if(hits)target_affine_cache_hits+=hits;
    if(misses)target_affine_cache_misses+=misses;
    if(vector_hits)target_affine_vector_hits+=vector_hits;
    if(vector_fallbacks)target_affine_vector_fallbacks+=vector_fallbacks;
    if(items)target_affine_mixed_items+=items;
    if(pixel_hits)target_affine_pixel_hits+=pixel_hits;
    if(pixel_fallbacks)target_affine_pixel_fallbacks+=pixel_fallbacks;
    return result;
}

/* Input specialization derived from the staged implementation above. Keep
 * its staged ABI/control intact. Only iteration/input loads and aggregate
 * accounting differ; numerical work, source barriers and commit order agree. */
__attribute__((noinline,optimize("O3"))) blt_result_t target_game_rotated_pool_models(
    const blt_demo_backend_t *cpu,uint32_t frame,const rb_pool *pool,
    unsigned start,unsigned *consumed)
{
    *consumed=start;
    if(!target_affine_mixed_enabled||!target_affine_slot_enabled||!blt_demo_queue_model_backend(cpu))return BLT_ERR_UNSUPPORTED;
#if defined(__riscv_flen) && __riscv_flen >= 64
    unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));if(mode)return BLT_ERR_UNSUPPORTED;
#elif !defined(__riscv)
    if(fegetround()!=FE_TONEAREST)return BLT_ERR_UNSUPPORTED;
#else
    return BLT_ERR_UNSUPPORTED;
#endif
    if(!affine_allocation_attempted){
        affine_allocation_attempted=true;
        void *allocation=calloc(1,sizeof(*affine_cache)+63u);
        if(allocation){
            affine_cache=(AffineCache *)(void *)(((uintptr_t)allocation+63u)&~(uintptr_t)63u);
            target_affine_pixel_ready=target_pixel_prepare(&affine_cache->transforms[AFFINE_CACHE],affine_cache->pixel_width_end,affine_cache->pixel_width_value,affine_cache->pixel_width_coarse,&affine_cache->pixel_width_runs);
        }
    }
    if(!affine_cache)return BLT_ERR_UNSUPPORTED;
    const blt_pixel_t *sources[3]={target_bullet_needle_art.pixels,target_bullet_teardrop_art.pixels,target_shot_chevron_art.pixels};
    blt_demo_model_span_t span={0};unsigned pending=0;++target_affine_mixed_calls;++target_rotated_fused_calls;
    unsigned hits=0,misses=0,vector_hits=0,vector_fallbacks=0,items=0;
    unsigned vector_enabled=target_affine_vector_enabled;
    unsigned pixel_enabled=target_affine_pixel_enabled&&target_affine_pixel_ready;
    unsigned pixel_hits=0,pixel_fallbacks=0;
    blt_result_t result=BLT_OK;
    unsigned i=start;
    for(;i<RB_CAPACITY;i=campaign_bullet_index_next(pool,i+1)){
        *consumed=i;
        const rb_bullet *b=&pool->bullets[i];
        if((b->type!=1&&b->type!=2)||i>=TARGET_BULLET_GEOMETRY_SLOTS||!isfinite(b->angle))break;
        float x=b->position.x,y=b->position.y,angle=b->angle;
        unsigned slot=i,art=b->type==1?1u:0u;
        if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f)){*consumed=i+1;continue;}
        unsigned pixel_index;
        bool immutable=pixel_enabled&&target_pixel_index(angle,art,&pixel_index);
        blt_demo_model_geometry_t *geometry;
        if(immutable){
            geometry=&affine_cache->transforms[AFFINE_CACHE+pixel_index];++pixel_hits;
        }else{
        if(pixel_enabled)++pixel_fallbacks;
        union {double d;uint64_t u;} key={.d=-90.0-(double)angle*(180.0/PI)};
        uint32_t mask=UINT32_C(1)<<(slot%32);
        bool was_valid=(affine_cache->valid[slot/32]&mask)!=0;
        bool missing=!was_valid||affine_cache->keys[slot]!=key.u;
        geometry=&affine_cache->transforms[slot];
        if(missing){
            uint64_t epoch=span.items?span.epoch:blt_demo_queue_source_epoch(cpu);
            if(epoch&&affine_cache->pinned_epoch[slot]==epoch){
                result=affine_mixed_finish(&span,&pending);if(result!=BLT_OK)goto done;
                result=blt_demo_queue_source_barrier(cpu,geometry,32);if(result!=BLT_OK)goto done;
            }
            double c,s;blt_result_t rc;
            if(vector_enabled&&rb_vector_slot_coefficients(slot,angle,&c,&s)&&
               target_vector_geometry(angle,c,s,&geometry->affine)){
                ++vector_hits;rc=BLT_OK;
            }else{
                ++vector_fallbacks;rc=affine_parameters(key.d,&geometry->affine);
            }
            if(rc!=BLT_OK){
                affine_cache->valid[slot/32]&=~(UINT32_C(1)<<(slot%32));
                result=affine_mixed_finish(&span,&pending);
                if(result==BLT_OK)result=rc;goto done;
            }
            affine_cache->keys[slot]=key.u;
            if(!was_valid)affine_cache->valid[slot/32]|=mask;
            ++misses;
        }else ++hits;
        }
        if(!span.items){
            result=blt_demo_queue_model_mixed_span(cpu,frame,sources,3,
                affine_cache->transforms,sizeof(affine_cache->transforms),&span);
            if(result!=BLT_OK)goto done;
        }
        if(target_game_bullet_size_sink){
        if(immutable){
            unsigned width=target_pixel_width(pixel_index,affine_cache->pixel_width_end,
                affine_cache->pixel_width_value,affine_cache->pixel_width_runs,affine_cache->pixel_width_coarse);
            target_game_bullet_size_model(x,y,width,width);
        }else target_game_bullet_size_model(x,y,geometry->affine.width,geometry->affine.height);
        }
        span.items[pending++]=(blt_demo_model_t){x,y,sources[art],geometry};
        /* Protect both unpublished descriptors and queued reads. A later
         * same-slot overwrite first commits this span, then uses the barrier. */
        if(!immutable)affine_cache->pinned_epoch[slot]=span.epoch;
        ++items;*consumed=i+1;
        if(pending==span.capacity){result=affine_mixed_finish(&span,&pending);if(result!=BLT_OK)goto done;}
    }
    *consumed=i;
    result=affine_mixed_finish(&span,&pending);
done:
    /* Counters are observed after capture. Sum the same completed operations
     * once per batch instead of issuing partial DDR writes for every sprite. */
    if(hits)target_affine_cache_hits+=hits;
    if(misses)target_affine_cache_misses+=misses;
    if(vector_hits)target_affine_vector_hits+=vector_hits;
    if(vector_fallbacks)target_affine_vector_fallbacks+=vector_fallbacks;
    if(items){target_affine_mixed_items+=items;target_rotated_fused_models+=items;}
    if(pixel_hits)target_affine_pixel_hits+=pixel_hits;
    if(pixel_fallbacks)target_affine_pixel_fallbacks+=pixel_fallbacks;
    return result;
}

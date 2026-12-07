/* Only the exact CPU backend may lend its currently owned framebuffer. Geometry
 * is resolved there before enqueueing, so its damage observer sees every write. */
#include <stdlib.h>
#ifndef __riscv
#include <fenv.h>
#endif
#include "target_laser_edges.h"
#define JOB_CAPACITY 2048u
_Static_assert(sizeof(blt_demo_job_t)==64,"GPU descriptor size");
_Static_assert(sizeof(blt_demo_model_geometry_t)==32,"GPU geometry size");
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(blt_demo_model_t)==16,"GPU model instance size");
#endif
#define MODEL_CAPACITY 4096u
#define LASER_CAPACITY 1024u
static struct {
    blt_demo_queue_submit_t submit,start;blt_demo_queue_wait_t wait;
    void *context,*allocation;
    unsigned pending_count;bool prefix_started;
    blt_demo_job_t *jobs;const blt_pixel_t **sources;
    blt_demo_backend_t backend;const blt_demo_backend_t *cpu;
    blt_pixel_t *frame_pixels;
    uint32_t frame;unsigned count;bool active,submitting;
    uint64_t epoch;
    bool affine,model,laser,laser_mask,vertices_allowed,vertices_batch;
    void *model_allocation;blt_demo_model_t *models;unsigned model_count;
    void *laser_allocation;LaserRasterGeometry *lasers;unsigned laser_count,laser_groups;
    blt_result_t failure;
} job_queue;
volatile uint32_t blt_queue_jobs,blt_queue_lists,blt_queue_prefix_flushes;
volatile uint32_t blt_queue_affine_jobs,blt_queue_model_instances;
volatile uint32_t blt_queue_span_instances,blt_queue_span_commits;
volatile uint32_t blt_queue_laser_instances;
volatile uint32_t blt_queue_alpha_jobs,blt_queue_alpha_done;

/* One prefix per frame. The prefix stays in the original arenas; subsequent
 * work uses only their unused suffix. Source barriers still drain BOTH before
 * an overlapping source/geometry write. No CPU pixel write may pass a drain. */
__attribute__((section(".data"))) volatile uint32_t blt_queue_async_prefix_enabled=2;
volatile uint32_t blt_queue_async_prefixes,blt_queue_async_waits;
__attribute__((section(".data"))) volatile uint32_t blt_queue_async_prefix_admitted=1;
#define ASYNC_PREFIX_MODELS 128u
static bool queue_async_allowed(void)
{return blt_queue_async_prefix_enabled&&blt_queue_async_prefix_admitted&&job_queue.start&&job_queue.wait;}
static unsigned queue_span_capacity(void)
{
    unsigned remaining=MODEL_CAPACITY-job_queue.model_count;
    if(queue_async_allowed()&&!job_queue.prefix_started&&job_queue.model_count<ASYNC_PREFIX_MODELS){
        unsigned first=ASYNC_PREFIX_MODELS-job_queue.model_count;
        if(first<remaining)remaining=first;
    }
    return remaining;
}
static blt_result_t queue_start_prefix(void)
{
    if(!queue_async_allowed()||job_queue.prefix_started||job_queue.model_count<ASYNC_PREFIX_MODELS)return BLT_OK;
    if(job_queue.submitting||!job_queue.count)return BLT_ERR_BUSY;
    job_queue.submitting=true;
    blt_result_t rc=job_queue.start(job_queue.context,job_queue.jobs,job_queue.sources,job_queue.count,false);
    job_queue.submitting=false;
    if(rc!=BLT_OK){job_queue.failure=rc;return rc;}
    job_queue.pending_count=job_queue.count;job_queue.prefix_started=true;
    ++blt_queue_async_prefixes;return BLT_OK;
}
static blt_result_t queue_flush(bool service)
{
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(!job_queue.count)return BLT_OK;
    if(job_queue.submitting)return BLT_ERR_BUSY;
    job_queue.submitting=true;
    unsigned first=job_queue.pending_count;
    blt_result_t rc=BLT_OK;
    if(first){
        /* Ordinary barriers cannot run logic. At frame end, a prefix which
           is the entire list may use the original immutable-final service. */
        rc=job_queue.wait(job_queue.context,service&&first==job_queue.count);
        ++blt_queue_async_waits;++blt_queue_lists;
    }
    if(rc==BLT_OK&&first<job_queue.count){
        rc=job_queue.submit(job_queue.context,job_queue.jobs+first,
            job_queue.sources+first,job_queue.count-first,service);
        ++blt_queue_lists;
    }
    job_queue.submitting=false;
    if(rc!=BLT_OK){job_queue.failure=rc;return rc;}
    for(unsigned i=0;i<job_queue.count;i++)
        if(job_queue.jobs[i].word[1]==4u||job_queue.jobs[i].word[1]==5u)++blt_queue_alpha_done;
    job_queue.pending_count=0;job_queue.count=job_queue.model_count=job_queue.laser_count=job_queue.laser_groups=0;if(!++job_queue.epoch)++job_queue.epoch;return BLT_OK;
}
static blt_result_t queue_room(void)
{
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(job_queue.count<JOB_CAPACITY)return BLT_OK;
    ++blt_queue_prefix_flushes;return queue_flush(false);
}
static blt_demo_job_t *queue_job(unsigned opcode,const blt_pixel_t *source,uint32_t dest,
    uint16_t width,uint16_t height,uint16_t src_stride,uint16_t dst_stride,
    blt_pixel_t color,blt_pixel_t key,bool extended)
{
    unsigned n=job_queue.count++;blt_demo_job_t *job=&job_queue.jobs[n];
    /* The prior descriptor already identifies its extended fields. Jobs are
       zeroed at allocation; only affine7 and laser9/11 populate words8..15. */
    unsigned previous=job->word[1];
    if(!extended&&(previous==7u||previous==9u||previous==11u))
        memset(job->word+8,0,8u*sizeof(uint32_t));
    job->word[0]=UINT32_C(0x51474a31);
    job->word[1]=opcode;job->word[2]=(uint32_t)(uintptr_t)source;
    job->word[3]=dest;job->word[4]=((uint32_t)height<<16)|width;
    job->word[5]=((uint32_t)src_stride<<16)|dst_stride;
    job->word[6]=((uint32_t)key<<16)|color;job->word[7]=255;
    job_queue.sources[n]=source;++blt_queue_jobs;return job;
}
static blt_result_t queue_destination(uint32_t addr,uint16_t stride,
    uint16_t width,uint16_t height,blt_pixel_t **pixels)
{
    if(!job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(addr<job_queue.frame||stride!=640u||!width||!height||width>640u||height>480u)
        return BLT_ERR_RANGE;
    uint32_t offset=addr-job_queue.frame,bytes=2u*((uint32_t)(height-1u)*640u+width);
    if(offset>640u*480u*2u-bytes)return BLT_ERR_RANGE;
    if(addr&1u)return BLT_ERR_ALIGNMENT;
    *pixels=job_queue.frame_pixels+offset/2u;
    if(damage_cpu==job_queue.cpu->ctx&&damage_sink)
        damage_sink(damage_context,addr,stride,width,height);
    return BLT_OK;
}
static blt_result_t queue_fill(void *unused,uint32_t addr,uint16_t stride,
    uint16_t width,uint16_t height,uint16_t color,uint32_t polls)
{
    (void)unused;(void)polls;blt_pixel_t *pixels;
    blt_result_t rc=queue_destination(addr,stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    rc=queue_room();if(rc!=BLT_OK)return rc;
    queue_job(1,NULL,addr,width,height,0,stride,color,0,false);return BLT_OK;
}
static blt_result_t queue_copy(void *unused,uint32_t src,uint16_t src_stride,
    uint32_t dst,uint16_t dst_stride,uint16_t width,uint16_t height,uint32_t polls)
{
    (void)unused;blt_pixel_t *pixels;
    blt_result_t rc=queue_destination(dst,dst_stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    rc=queue_flush(false);
    if(rc!=BLT_OK)return rc;
    return job_queue.cpu->copy(job_queue.cpu->ctx,src,src_stride,dst,dst_stride,width,height,polls);
}
blt_result_t blt_demo_queue_configure(blt_demo_queue_submit_t submit,void *context)
{
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(submit&&!job_queue.allocation){
        job_queue.allocation=malloc(JOB_CAPACITY*sizeof(blt_demo_job_t)+63u);
        job_queue.sources=malloc(JOB_CAPACITY*sizeof(*job_queue.sources));
        if(!job_queue.allocation||!job_queue.sources){
            free(job_queue.allocation);free(job_queue.sources);
            job_queue.allocation=NULL;job_queue.sources=NULL;return BLT_ERR_HW;
        }
        job_queue.jobs=(blt_demo_job_t *)(void *)(((uintptr_t)job_queue.allocation+63u)&~(uintptr_t)63u);
        memset(job_queue.jobs,0,JOB_CAPACITY*sizeof(*job_queue.jobs));
    }
    job_queue.submit=submit;job_queue.start=NULL;job_queue.wait=NULL;job_queue.context=context;job_queue.affine=job_queue.model=job_queue.laser=job_queue.laser_mask=false;
    job_queue.vertices_allowed=job_queue.vertices_batch=false;return BLT_OK;
}
blt_result_t blt_demo_queue_configure_async(blt_demo_queue_submit_t start,blt_demo_queue_wait_t wait)
{
    if(job_queue.active||job_queue.submitting||job_queue.pending_count)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(!!start!=!!wait)return BLT_ERR_NULL;
    if(start&&!job_queue.submit)return BLT_ERR_UNSUPPORTED;
    job_queue.start=start;job_queue.wait=wait;return BLT_OK;
}
bool blt_demo_queue_enabled(void)
{return job_queue.submit&&job_queue.failure==BLT_OK;}
bool blt_demo_queue_quiescent(void)
{return !job_queue.active&&!job_queue.submitting&&!job_queue.pending_count&&!job_queue.count&&!job_queue.model_count&&
    !job_queue.laser_count&&job_queue.failure==BLT_OK;}
bool blt_demo_queue_backend(const blt_demo_backend_t *backend)
{return backend==&job_queue.backend&&job_queue.active;}
uint64_t blt_demo_queue_source_epoch(const blt_demo_backend_t *backend)
{return blt_demo_queue_backend(backend)&&job_queue.count?job_queue.epoch:0;}
blt_result_t blt_demo_queue_enable_affine(bool enabled)
{
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(enabled&&!job_queue.submit)return BLT_ERR_UNSUPPORTED;
    job_queue.affine=enabled;return BLT_OK;
}
bool blt_demo_queue_affine_backend(const blt_demo_backend_t *backend)
{return job_queue.affine&&blt_demo_queue_backend(backend);}
blt_result_t blt_demo_queue_enable_model(bool enabled)
{
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(enabled&&(!job_queue.submit||!job_queue.affine))return BLT_ERR_UNSUPPORTED;
    if(enabled&&!job_queue.model_allocation){
        job_queue.model_allocation=malloc(MODEL_CAPACITY*sizeof(blt_demo_model_t)+15u);
        if(!job_queue.model_allocation)return BLT_ERR_HW;
        job_queue.models=(blt_demo_model_t *)(void *)(((uintptr_t)job_queue.model_allocation+15u)&~(uintptr_t)15u);
    }
    job_queue.model=enabled;return BLT_OK;
}
bool blt_demo_queue_model_backend(const blt_demo_backend_t *backend)
{return job_queue.model&&blt_demo_queue_affine_backend(backend);}
blt_result_t blt_demo_queue_enable_laser(bool enabled)
{
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(enabled&&!job_queue.submit)return BLT_ERR_UNSUPPORTED;
    if(enabled&&!job_queue.laser_allocation){
        job_queue.laser_allocation=malloc(LASER_CAPACITY*sizeof(LaserRasterGeometry)+31u);
        if(!job_queue.laser_allocation)return BLT_ERR_HW;
        job_queue.lasers=(LaserRasterGeometry *)(void *)(((uintptr_t)job_queue.laser_allocation+31u)&~(uintptr_t)31u);
    }
    job_queue.laser=enabled;if(enabled){job_queue.laser_mask=false;job_queue.vertices_allowed=job_queue.vertices_batch=false;}return BLT_OK;
}
blt_result_t blt_demo_queue_enable_laser_mask(bool enabled)
{
    if(!enabled){
        if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
        if(job_queue.failure!=BLT_OK)return job_queue.failure;
        job_queue.laser_mask=false;job_queue.vertices_allowed=job_queue.vertices_batch=false;return BLT_OK;
    }
    blt_result_t rc=blt_demo_queue_enable_laser(true);if(rc!=BLT_OK)return rc;
    job_queue.laser=false;job_queue.laser_mask=true;return BLT_OK;
}
bool blt_demo_queue_laser_backend(const blt_demo_backend_t *backend)
{return (job_queue.laser||job_queue.laser_mask)&&blt_demo_queue_backend(backend);}
bool blt_demo_queue_laser_mask_backend(const blt_demo_backend_t *backend)
{return job_queue.laser_mask&&blt_demo_queue_backend(backend);}
bool blt_demo_queue_laser_mask_enabled(void)
{return job_queue.laser_mask;}
blt_result_t blt_demo_queue_enable_laser_vertices(bool enabled)
{
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(enabled&&(!job_queue.submit||!job_queue.laser_mask))return BLT_ERR_UNSUPPORTED;
    job_queue.vertices_allowed=enabled;job_queue.vertices_batch=false;return BLT_OK;
}
bool blt_demo_queue_laser_vertices_backend(const blt_demo_backend_t *backend)
{return job_queue.vertices_batch&&blt_demo_queue_laser_mask_backend(backend);}
bool blt_demo_queue_laser_vertices_enabled(void)
{return job_queue.vertices_batch;}
static bool queue_round_nearest(void)
{
#if defined(__riscv) && defined(__riscv_flen)
    unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));return mode==0;
#elif !defined(__riscv)
    return fegetround()==FE_TONEAREST;
#else
    return false;
#endif
}
blt_result_t blt_demo_queue_laser_pending(const LaserRasterGeometry **geometry,unsigned *count)
{
    if(!geometry||!count)return BLT_ERR_NULL;
    if(!job_queue.submitting)return BLT_ERR_BUSY;
    *geometry=job_queue.lasers;*count=job_queue.laser_count;return BLT_OK;
}
static blt_result_t queue_laser_capture(const blt_demo_backend_t *backend,uint32_t frame,
    const LaserRasterGeometry *geometry,const LaserRasterPoint *vertices,blt_pixel_t color)
{
    if(!blt_demo_queue_laser_backend(backend))return BLT_ERR_UNSUPPORTED;
    if(job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(!geometry&&!vertices)return BLT_ERR_NULL;
    if(vertices&&!job_queue.vertices_batch)return BLT_ERR_UNSUPPORTED;
    if(frame!=job_queue.frame)return BLT_ERR_RANGE;
    blt_result_t rc;
    if(job_queue.laser_count==LASER_CAPACITY){
        ++blt_queue_prefix_flushes;rc=queue_flush(false);if(rc!=BLT_OK)return rc;
    }
    unsigned opcode=job_queue.laser_mask?11u:9u;
    bool append=job_queue.count>job_queue.pending_count&&job_queue.jobs[job_queue.count-1].word[1]==opcode&&
        job_queue.jobs[job_queue.count-1].word[6]==color;
    if(job_queue.laser_mask&&!append&&job_queue.laser_groups==64){
        ++blt_queue_prefix_flushes;rc=queue_flush(false);if(rc!=BLT_OK)return rc;
    }
    if(!append){rc=queue_room();if(rc!=BLT_OK)return rc;}
    unsigned first=job_queue.laser_count++;
    LaserRasterGeometry *item=&job_queue.lasers[first];
    if(job_queue.vertices_batch){
        memcpy(item->vertex,vertices?vertices:geometry->vertex,sizeof item->vertex);
        memset(item->word+32,0,8u*sizeof(uint32_t));
    }else memcpy(item,geometry,sizeof *item);
    unsigned group=0;
    if(job_queue.laser_mask){
        group=append?job_queue.jobs[job_queue.count-1].word[9]:job_queue.laser_groups++;
        item->word[32]=group|(append?0u:256u);
    }
    if(append)++job_queue.jobs[job_queue.count-1].word[4];
    else{
        blt_demo_job_t *job=queue_job(opcode,(const blt_pixel_t *)(const void *)item,frame,1,1,0,640,color,0,true);
        job->word[8]=UINT32_C(0x02800000)+(job_queue.laser_mask?group*UINT32_C(0x5400):first*4u);
        memset(job->word+9,0,7u*sizeof(uint32_t));
        if(job_queue.laser_mask)job->word[9]=group;
        if(damage_cpu==job_queue.cpu->ctx&&damage_sink)
            damage_sink(damage_context,frame+UINT32_C(0x5100),640,384,448);
    }
    ++blt_queue_laser_instances;return BLT_OK;
}
blt_result_t blt_demo_queue_laser(const blt_demo_backend_t *backend,uint32_t frame,
    const LaserRasterGeometry *geometry,blt_pixel_t color)
{return queue_laser_capture(backend,frame,geometry,NULL,color);}
blt_result_t blt_demo_queue_laser_vertices(const blt_demo_backend_t *backend,uint32_t frame,
    const LaserRasterPoint *vertices,blt_pixel_t color)
{return queue_laser_capture(backend,frame,NULL,vertices,color);}
static blt_result_t queue_model_validate(const blt_demo_backend_t *backend,uint32_t frame,
    const blt_pixel_t *source,const blt_demo_model_geometry_t *geometry)
{
    if(!blt_demo_queue_model_backend(backend))return BLT_ERR_UNSUPPORTED;
    if(job_queue.submitting)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(!source||!geometry)return BLT_ERR_NULL;
    if(frame!=job_queue.frame)return BLT_ERR_RANGE;
    if(((uintptr_t)source&3u)||((uintptr_t)geometry&31u))return BLT_ERR_ALIGNMENT;
    uintptr_t first=(uintptr_t)job_queue.frame_pixels,last=first+640u*480u*2u;
    uintptr_t src=(uintptr_t)source,params=(uintptr_t)geometry;
    if(src>UINTPTR_MAX-512u||params>UINTPTR_MAX-32u)return BLT_ERR_RANGE;
    if((src<last&&first<src+512u)||(params<last&&first<params+32u))return BLT_ERR_OVERLAP;
    return BLT_OK;
}
blt_result_t blt_demo_queue_model(const blt_demo_backend_t *backend,uint32_t frame,
    const blt_pixel_t *source,const blt_demo_model_geometry_t *geometry,float x,float y)
{
    blt_result_t checked=queue_model_validate(backend,frame,source,geometry);
    if(checked!=BLT_OK)return checked;
    blt_result_t rc=BLT_OK;
    if(job_queue.model_count==MODEL_CAPACITY){++blt_queue_prefix_flushes;rc=queue_flush(false);if(rc!=BLT_OK)return rc;}
    bool append=job_queue.count>job_queue.pending_count&&job_queue.jobs[job_queue.count-1].word[1]==8;
    if(!append){rc=queue_room();if(rc!=BLT_OK)return rc;}
    blt_demo_model_t *item=&job_queue.models[job_queue.model_count++];
    item->x=x;item->y=y;item->source=source;item->geometry=geometry;
    if(append)++job_queue.jobs[job_queue.count-1].word[4];
    else queue_job(8,(const blt_pixel_t *)(const void *)item,frame,1,1,0,640,0,0xf81f,false);
    ++blt_queue_model_instances;return queue_start_prefix();
}
blt_result_t blt_demo_queue_model_span(const blt_demo_backend_t *backend,uint32_t frame,
    const blt_pixel_t *source,const blt_demo_model_geometry_t *geometry,blt_demo_model_span_t *span)
{
    if(!span)return BLT_ERR_NULL;
    blt_result_t rc=queue_model_validate(backend,frame,source,geometry);
    if(rc!=BLT_OK)return rc;
    if(job_queue.model_count==MODEL_CAPACITY){++blt_queue_prefix_flushes;rc=queue_flush(false);if(rc!=BLT_OK)return rc;}
    if(job_queue.count==job_queue.pending_count||job_queue.jobs[job_queue.count-1].word[1]!=8){rc=queue_room();if(rc!=BLT_OK)return rc;}
    *span=(blt_demo_model_span_t){job_queue.models+job_queue.model_count,source,geometry,
        job_queue.model_count,queue_span_capacity(),job_queue.count,job_queue.epoch};
    return BLT_OK;
}
blt_result_t blt_demo_queue_model_mixed_span(const blt_demo_backend_t *backend,uint32_t frame,
    const blt_pixel_t *const *sources,unsigned count,const blt_demo_model_geometry_t *geometry,
    size_t geometry_bytes,blt_demo_model_span_t *span)
{
    if(!sources||!count||geometry_bytes<32)return BLT_ERR_NULL;
    for(unsigned i=0;i<count;i++){
        blt_result_t rc=queue_model_validate(backend,frame,sources[i],geometry);
        if(rc!=BLT_OK)return rc;
    }
    uintptr_t first=(uintptr_t)job_queue.frame_pixels,last=first+640u*480u*2u,params=(uintptr_t)geometry;
    if(params>UINTPTR_MAX-geometry_bytes)return BLT_ERR_RANGE;
    if(params<last&&first<params+geometry_bytes)return BLT_ERR_OVERLAP;
    return blt_demo_queue_model_span(backend,frame,sources[0],geometry,span);
}
static blt_result_t queue_model_commit(blt_demo_model_span_t *span,unsigned count,bool mixed)
{
    if(!span||!span->items)return BLT_ERR_NULL;
    if(count>span->capacity)return BLT_ERR_RANGE;
    if(!job_queue.active||job_queue.submitting||span->epoch!=job_queue.epoch||
       span->first!=job_queue.model_count||span->jobs!=job_queue.count)return BLT_ERR_BUSY;
    if(span->items!=job_queue.models+job_queue.model_count||span->capacity!=queue_span_capacity())return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    blt_result_t rc=queue_model_validate(&job_queue.backend,job_queue.frame,span->source,span->geometry);
    if(rc!=BLT_OK)return rc;
    if(count){
        if(!mixed)for(unsigned i=0;i<count;++i){span->items[i].source=span->source;span->items[i].geometry=span->geometry;}
        if(job_queue.count>job_queue.pending_count&&job_queue.jobs[job_queue.count-1].word[1]==8)
            job_queue.jobs[job_queue.count-1].word[4]+=count;
        else queue_job(8,(const blt_pixel_t *)(const void *)span->items,job_queue.frame,(uint16_t)count,1,0,640,0,0xf81f,false);
        job_queue.model_count+=count;blt_queue_model_instances+=count;
        blt_queue_span_instances+=count;++blt_queue_span_commits;
    }
    span->items=NULL;
    return count?queue_start_prefix():BLT_OK;
}
blt_result_t blt_demo_queue_model_commit(blt_demo_model_span_t *span,unsigned count)
{return queue_model_commit(span,count,false);}
blt_result_t blt_demo_queue_model_mixed_commit(blt_demo_model_span_t *span,unsigned count)
{return queue_model_commit(span,count,true);}
blt_result_t blt_demo_queue_begin(const blt_demo_backend_t *cpu,uint32_t frame,
    const blt_demo_backend_t **backend)
{
    if(!backend)return BLT_ERR_NULL;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    if(!job_queue.submit)return BLT_ERR_UNSUPPORTED;
    if(job_queue.active||job_queue.submitting)return BLT_ERR_BUSY;
    if(frame!=UINT32_C(0x01100040)&&frame!=UINT32_C(0x01900040))return BLT_ERR_RANGE;
    if(!cpu||!cpu->ctx)return BLT_ERR_NULL;
    if(cpu->fill!=blt_demo_cpu_fill||cpu->copy!=blt_demo_cpu_copy)return BLT_ERR_UNSUPPORTED;
    /* Validation is not a foreground write. The private region view prevents
       the original context's damage sink from marking the whole static HUD. */
    blt_demo_cpu_backend_t check=*(blt_demo_cpu_backend_t *)cpu->ctx;
    blt_pixel_t *pixels;
    blt_result_t rc=blt_demo_cpu_resolve(&check,frame,640,640,480,&pixels);
    if(rc!=BLT_OK)return rc;
    job_queue.backend=(blt_demo_backend_t){queue_fill,queue_copy,&job_queue};
    job_queue.cpu=cpu;job_queue.frame=frame;job_queue.pending_count=0;job_queue.prefix_started=false;job_queue.count=job_queue.model_count=job_queue.laser_count=job_queue.laser_groups=0;job_queue.active=true;
    job_queue.frame_pixels=pixels;
    /* The ROM producer implements the original RNE raster policy. Choose one
       ABI for the entire owned frame, including all prefix flushes. */
    job_queue.vertices_batch=job_queue.vertices_allowed&&job_queue.laser_mask&&queue_round_nearest();
    if(!++job_queue.epoch)++job_queue.epoch;
    *backend=&job_queue.backend;return BLT_OK;
}
blt_result_t blt_demo_queue_finish(bool service)
{
    if(!job_queue.active)return BLT_ERR_BUSY;
    blt_result_t rc=queue_flush(service);job_queue.active=false;return rc;
}
blt_result_t blt_demo_queue_source_barrier(const blt_demo_backend_t *backend,
    const void *source,size_t bytes)
{
    if(backend!=&job_queue.backend)return BLT_OK;
    if(!job_queue.active)return BLT_ERR_BUSY;
    if(job_queue.failure!=BLT_OK)return job_queue.failure;
    uintptr_t first=(uintptr_t)source,last=first+bytes;
    if(last<first)return BLT_ERR_RANGE;
    for(unsigned i=0;i<job_queue.count;i++)if(job_queue.sources[i]){
        const blt_demo_job_t *j=&job_queue.jobs[i];
        uintptr_t s=(uintptr_t)job_queue.sources[i];
        if(j->word[1]==8){
            const blt_demo_model_t *items=(const blt_demo_model_t *)(const void *)job_queue.sources[i];
            unsigned count=j->word[4]&65535u;
            for(unsigned k=0;k<count;k++){
                uintptr_t texture=(uintptr_t)items[k].source,params=(uintptr_t)items[k].geometry;
                if((first<texture+512u&&texture<last)||(first<params+32u&&params<last)){
                    ++blt_queue_prefix_flushes;return queue_flush(false);
                }
            }
        }
        size_t length=(j->word[1]==9||j->word[1]==11)?(size_t)(j->word[4]&65535u)*sizeof(LaserRasterGeometry):
            j->word[1]==8?(size_t)(j->word[4]&65535u)*sizeof(blt_demo_model_t):
            j->word[1]==7?512u:2u*((size_t)((j->word[4]>>16)-1u)*(j->word[5]>>16)+(j->word[4]&65535u));
        if(first<s+length&&s<last){++blt_queue_prefix_flushes;return queue_flush(false);}
    }
    return BLT_OK;
}
blt_result_t blt_demo_queue_sprite(const blt_demo_backend_t *backend,
    uint32_t dst,uint16_t stride,const blt_pixel_t *src,uint16_t sw,uint16_t sh,
    uint16_t sx,uint16_t sy,uint16_t width,uint16_t height,blt_pixel_t key,
    bool stable_source)
{
    if(backend!=&job_queue.backend)return BLT_ERR_UNSUPPORTED;
    if(!src)return BLT_ERR_NULL;
    if(!sw||!sh||!width||!height)return BLT_ERR_ZERO_DIM;
    if(sw>64u||sh>64u)return BLT_ERR_GEOMETRY;
    if((uint32_t)sx+width>sw||(uint32_t)sy+height>sh)return BLT_ERR_RANGE;
    blt_pixel_t *pixels;blt_result_t rc=queue_destination(dst,stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    uintptr_t s=(uintptr_t)src,se=s+(size_t)sw*sh*2u,d=(uintptr_t)pixels;
    if((s&1u)||se<s)return BLT_ERR_ALIGNMENT;
    if(s<d+2u*((size_t)(height-1u)*stride+width)&&d<se)return BLT_ERR_OVERLAP;
    /* Temporary rotated pixels live on a caller's stack. Complete the prefix,
       then consume those pixels immediately through the original CPU path. */
    if(!stable_source){
        rc=queue_flush(false);if(rc!=BLT_OK)return rc;
        return blt_demo_cpu_keyed_sprite_runs(job_queue.cpu,dst,stride,src,sw,sh,sx,sy,width,height,key,NULL);
    }
    rc=queue_room();if(rc!=BLT_OK)return rc;
    queue_job(3,src+(size_t)sy*sw+sx,dst,width,height,sw,stride,0,key,false);return BLT_OK;
}
blt_result_t blt_demo_queue_affine_clipped(const blt_demo_backend_t *backend,uint32_t dst,
    uint16_t stride,const blt_pixel_t *source,const blt_demo_affine_t *transform,
    uint16_t sx,uint16_t sy,uint16_t width,uint16_t height,uint32_t version)
{
    if(!blt_demo_queue_affine_backend(backend))return BLT_ERR_UNSUPPORTED;
    if(!source||!transform)return BLT_ERR_NULL;
    if((uintptr_t)source&3u)return BLT_ERR_UNSUPPORTED;
    if(!transform->width||!transform->height||transform->width>48||transform->height>48)return BLT_ERR_GEOMETRY;
    if(!width||!height||(uint32_t)sx+width>transform->width||(uint32_t)sy+height>transform->height)return BLT_ERR_RANGE;
    int32_t cx=transform->q[2],cy=transform->q[5];
    if(sx||sy){
        int64_t x=(int64_t)cx+(int64_t)transform->q[0]*sx+(int64_t)transform->q[1]*sy;
        int64_t y=(int64_t)cy+(int64_t)transform->q[3]*sx+(int64_t)transform->q[4]*sy;
        if(x<INT32_MIN||x>INT32_MAX||y<INT32_MIN||y>INT32_MAX)return BLT_ERR_RANGE;
        cx=(int32_t)x;cy=(int32_t)y;
    }
    blt_pixel_t *pixels;blt_result_t rc=queue_destination(dst,stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    rc=queue_room();if(rc!=BLT_OK)return rc;
    blt_demo_job_t *job=queue_job(7,source,dst,width,height,16,stride,0,0xf81f,true);
    ++blt_queue_affine_jobs;
    job->word[8]=(uint32_t)transform->q[0];job->word[9]=(uint32_t)transform->q[1];job->word[10]=(uint32_t)cx;
    job->word[11]=(uint32_t)transform->q[3];job->word[12]=(uint32_t)transform->q[4];job->word[13]=(uint32_t)cy;
    job->word[14]=UINT32_C(0x00100010);job->word[15]=version;return BLT_OK;
}
blt_result_t blt_demo_queue_affine(const blt_demo_backend_t *backend,uint32_t dst,
    uint16_t stride,const blt_pixel_t *source,const blt_demo_affine_t *transform,uint32_t version)
{
    return blt_demo_queue_affine_clipped(backend,dst,stride,source,transform,0,0,
        transform?transform->width:0,transform?transform->height:0,version);
}

blt_result_t blt_demo_queue_copy_stable(const blt_demo_backend_t *backend,
    uint32_t dst,uint16_t stride,const blt_pixel_t *src,uint16_t src_stride,
    uint16_t width,uint16_t height)
{
    if(backend!=&job_queue.backend)return BLT_ERR_UNSUPPORTED;
    if(!src)return BLT_ERR_NULL;
    if(!width||!height)return BLT_ERR_ZERO_DIM;
    if(src_stride<width)return BLT_ERR_STRIDE;
    blt_pixel_t *pixels;blt_result_t rc=queue_destination(dst,stride,width,height,&pixels);
    if(rc!=BLT_OK)return rc;
    uintptr_t first=(uintptr_t)src;
    size_t bytes=2u*((size_t)(height-1u)*src_stride+width);
    uintptr_t last=first+bytes,frame=(uintptr_t)job_queue.frame_pixels;
    if(first&1u)return BLT_ERR_ALIGNMENT;
    if(last<first)return BLT_ERR_RANGE;
    if(first<frame+640u*480u*2u&&frame<last)return BLT_ERR_OVERLAP;
    rc=queue_room();if(rc!=BLT_OK)return rc;
    queue_job(2,src,dst,width,height,src_stride,stride,0,0,false);return BLT_OK;
}

/* A CPU compositor may only read/modify pixels after all preceding GPU writes. */
blt_result_t blt_demo_queue_drain(const blt_demo_backend_t *backend)
{
 if(backend!=&job_queue.backend)return BLT_OK;
 if(!job_queue.active)return BLT_ERR_BUSY;
 return queue_flush(false);
}
blt_result_t blt_demo_queue_alpha(const blt_demo_backend_t *backend,uint32_t dst,uint16_t stride,
 const blt_pixel_t *source,uint16_t source_stride,uint16_t width,uint16_t height,
 blt_pixel_t key,uint8_t alpha,bool keyed)
{
 if(backend!=&job_queue.backend)return BLT_ERR_UNSUPPORTED;
 if(!source)return BLT_ERR_NULL;
 if(!width||!height||source_stride<width)return BLT_ERR_GEOMETRY;
 if(!alpha)return BLT_OK;
 blt_pixel_t *pixels;blt_result_t rc=queue_destination(dst,stride,width,height,&pixels);if(rc!=BLT_OK)return rc;
 uintptr_t first=(uintptr_t)source,bytes=2u*((size_t)(height-1u)*source_stride+width),last=first+bytes;
 uintptr_t d=(uintptr_t)pixels,de=d+2u*((size_t)(height-1u)*stride+width);
 if((first&1u)||last<first)return BLT_ERR_ALIGNMENT;
 if(first<de&&d<last)return BLT_ERR_OVERLAP;
 rc=queue_room();if(rc!=BLT_OK)return rc;
 unsigned opcode=alpha==255?(keyed?3u:2u):(keyed?5u:4u);
 blt_demo_job_t *job=queue_job(opcode,source,dst,width,height,source_stride,stride,0,key,false);
 job->word[7]=alpha;if(opcode==4u||opcode==5u)++blt_queue_alpha_jobs;
 return BLT_OK;
}

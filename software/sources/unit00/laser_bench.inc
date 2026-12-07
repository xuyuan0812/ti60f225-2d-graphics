#include <math.h>
volatile uint32_t app_laser_selftest_stage,app_laser_selftest_result,app_laser_bad_pixel;
volatile uint32_t app_laser_alias_stale_cached;
volatile uint64_t app_laser_cpu_ticks,app_laser_gpu_ticks;
static blt_result_t laser_bench_submit(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    (void)unused;(void)sources;(void)service;
    const LaserRasterGeometry *geometry;unsigned beams;
    blt_result_t rc=blt_demo_queue_laser_pending(&geometry,&beams);if(rc!=BLT_OK)return rc;
    rc=native_laser_preflight(geometry,beams,false);if(rc!=BLT_OK)return rc;
    rc=queue_bench_submit((QueueBenchJob *)(void *)jobs,count);
    if(rc==BLT_OK)demo9_from_device();
    return rc;
}
static blt_result_t qualify_asset_read_alias(void)
{
    /* Warm a canonical private-buffer cache line, then replace it by GPU DMA.
     * Preflight must observe fresh count data via82 without global invalidation. */
    REG(LASER_AUX_BASE)=UINT32_C(0x6e5a41c3);demo9_from_device();
    volatile uint32_t warm=REG(LASER_AUX_BASE);(void)warm;
    _Alignas(64) QueueBenchJob alias_job;
    queue_bench_job(&alias_job,1,0,LASER_AUX_BASE,2,1,0,2,0x1357);
    blt_result_t rc=queue_bench_submit(&alias_job,1);if(rc!=BLT_OK)return rc;
    demo9_to_device();
    app_laser_alias_stale_cached=REG(LASER_AUX_BASE)==UINT32_C(0x6e5a41c3);
    if(REG(LASER_AUX_BASE|UINT32_C(0x80000000))!=UINT32_C(0x13571357))return BLT_ERR_HW;
    return BLT_OK;
}
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_laser_renderer(void)
{
    if(!(mmio_read(0,BLT_REG_CAPS)&512u))return BLT_OK;
    if(app_alias_selftest_result!=1)return BLT_ERR_HW;
    app_laser_selftest_stage=1;
    blt_result_t rc=qualify_asset_read_alias();if(rc!=BLT_OK)return rc;
    blt_demo_cpu_backend_t cpu={0};blt_demo_backend_t backend;
    blt_demo_cpu_region_t regions[2]={{DEMO9_FRAME_A,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640u*480u},
                                    {DEMO9_FRAME_B,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,640u*480u}};
    rc=blt_demo_cpu_backend_init(&cpu,regions,2,&backend);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_configure(laser_bench_submit,NULL);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_enable_laser(true);if(rc!=BLT_OK)return rc;
    for(unsigned pass=0;pass<4;pass++){
        uint32_t original=pass%2?DEMO9_FRAME_B:DEMO9_FRAME_A,device=pass%2?DEMO9_FRAME_A:DEMO9_FRAME_B;
        for(unsigned side=0;side<2;side++){
            rc=blt_cpu_fill(regions[side].pixels,640,0,0,640,480,0x0841);if(rc!=BLT_OK)return rc;
        }
        const blt_demo_backend_t *queued;
        uint32_t beams_before=blt_queue_laser_instances,exceptions_before=app_laser_fixed_exceptions;
        rc=blt_demo_queue_begin(&backend,device,&queued);if(rc!=BLT_OK)return rc;
        uint64_t cpu_ticks=0,began;
        for(unsigned k=0;k<65;k++){
            float angle=k<8?(float)(k%4)*1.5707963267948966f:(float)(k*37u+pass*13u)*.017453292519943295f;
            float cx=(float)((k*37u)%448u)-32.0f+.001f,cy=(float)((k*17u)%512u)-32.0f;
            float width=(float)((k*23u)%460u),height=(float)((k*7u)%31u);
            double co=cosf(angle),si=sinf(angle),norm=co*co+si*si;
            LaserRasterPoint vertex[4];LaserRasterGeometry geometry;
            static const int sx[4]={-1,1,1,-1},sy[4]={-1,-1,1,1};
            for(unsigned corner=0;corner<4;corner++){
                double x=(double)cx-192.0f+sx[corner]*(double)width/2;
                double y=(double)cy-224.0f+sy[corner]*(double)height/2;
                vertex[corner]=(LaserRasterPoint){192.0f+(x*co-y*si)/norm,224.0f+(x*si+y*co)/norm};
            }
            if(!target_laser_prepare_geometry(vertex,&geometry))return BLT_ERR_GEOMETRY;
            uint16_t color=k<33?0x7ff0:k<64?0xf81f:0x8001;
            began=demo9_ticks();
            for(unsigned y=0;y<448;y++){
                uint32_t span=target_laser_exact_span(&geometry,y);unsigned left=span&511u,right=span>>9;
                if(right>left){rc=backend.fill(backend.ctx,original+2u*((y+16u)*640u+left+128u),640,(uint16_t)(right-left),1,color,1);if(rc!=BLT_OK)return rc;}
            }
            cpu_ticks+=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
            began=demo9_ticks();rc=blt_demo_queue_laser(queued,device,&geometry,color);
            app_laser_gpu_ticks+=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
            if(k==16||k==48){
                /* Interleaved legacy work is visible between laser batches. */
                rc=backend.fill(backend.ctx,original+2u*(128u+200u*640u),640,57,3,0x07e0,1);if(rc!=BLT_OK)return rc;
                rc=queued->fill(queued->ctx,device+2u*(128u+200u*640u),640,57,3,0x07e0,1);if(rc!=BLT_OK)return rc;
            }
        }
        app_laser_cpu_ticks+=cpu_ticks;app_laser_selftest_stage=2;
        began=demo9_ticks();rc=blt_demo_queue_finish(false);app_laser_gpu_ticks+=demo9_ticks()-began;
        if(rc!=BLT_OK)return rc;
        if(blt_queue_laser_instances-beams_before!=65||app_laser_fixed_exceptions==exceptions_before)return BLT_ERR_HW;
        app_laser_selftest_stage=3;demo9_from_device();
        for(unsigned i=0;i<640u*480u;i++)if(PIXEL(original+2u*i)!=PIXEL(device+2u*i)){
            app_laser_bad_pixel=1u+pass*640u*480u+i;return BLT_ERR_HW;
        }
        if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    }
    rc=blt_demo_queue_configure(NULL,NULL);if(rc!=BLT_OK)return rc;
    app_laser_selftest_stage=4;app_laser_selftest_result=1;return BLT_OK;
}

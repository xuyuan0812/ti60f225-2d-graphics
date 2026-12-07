volatile uint32_t app_affine_selftest_stage,app_affine_selftest_result,app_affine_bad_pixel;
volatile uint64_t app_affine_cpu_ticks,app_affine_gpu_ticks;
static blt_result_t affine_bench_submit(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    (void)unused;(void)sources;(void)service;
    blt_result_t rc=queue_bench_submit((QueueBenchJob *)(void *)jobs,count);
    if(rc==BLT_OK)demo9_from_device();
    return rc;
}
/* Compare the real queued sampler with the existing CPU rotation on all pixels.
 * Scanout and game clocks are still disabled; these are never game frames. */
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_affine_renderer(void)
{
    if(!(mmio_read(0,BLT_REG_CAPS)&64u))return BLT_OK;
    app_affine_selftest_stage=1;
    blt_demo_cpu_backend_t cpu={0};blt_demo_backend_t backend;
    blt_demo_cpu_region_t regions[2]={{DEMO9_FRAME_A,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640u*480u},
                                    {DEMO9_FRAME_B,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,640u*480u}};
    blt_result_t rc=blt_demo_cpu_backend_init(&cpu,regions,2,&backend);
    if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_configure(affine_bench_submit,NULL);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_enable_affine(true);if(rc!=BLT_OK)return rc;
    for(unsigned side=0;side<2;side++){
        rc=blt_cpu_fill(regions[side].pixels,640,0,0,640,480,0x0841);if(rc!=BLT_OK)return rc;
    }
    const target_game_sprite_t *art[3]={&target_bullet_needle_art,&target_bullet_teardrop_art,&target_shot_chevron_art};
    uint64_t began=demo9_ticks();
    for(unsigned k=0;k<400;k++){
        float x=k<12?192.5f:(float)((k*37u)%416u)-15.5f;
        float y=k<12?224.5f:(float)((k*17u)%480u)-15.5f;
        double degrees=k<12?(double)(k%4)*90.0:(double)k*37.15625-720.0;
        rc=target_game_sprite_rotated(&backend,DEMO9_FRAME_A,art[k%3],x,y,degrees);
        if(rc!=BLT_OK)return rc;
    }
    app_affine_cpu_ticks=demo9_ticks()-began;app_affine_selftest_stage=2;
    const blt_demo_backend_t *queued;
    uint32_t affine_before=blt_queue_affine_jobs;
    began=demo9_ticks();rc=blt_demo_queue_begin(&backend,DEMO9_FRAME_B,&queued);if(rc!=BLT_OK)return rc;
    for(unsigned k=0;k<400;k++){
        float x=k<12?192.5f:(float)((k*37u)%416u)-15.5f;
        float y=k<12?224.5f:(float)((k*17u)%480u)-15.5f;
        double degrees=k<12?(double)(k%4)*90.0:(double)k*37.15625-720.0;
        rc=target_game_sprite_rotated(queued,DEMO9_FRAME_B,art[k%3],x,y,degrees);
        if(rc!=BLT_OK)return rc;
    }
    rc=blt_demo_queue_finish(false);if(rc!=BLT_OK)return rc;
    if(blt_queue_affine_jobs-affine_before<16u)return BLT_ERR_HW;
    app_affine_gpu_ticks=demo9_ticks()-began;app_affine_selftest_stage=3;
    demo9_from_device();
    for(unsigned i=0;i<640u*480u;i++)if(PIXEL(DEMO9_FRAME_A+2u*i)!=PIXEL(DEMO9_FRAME_B+2u*i)){
        app_affine_bad_pixel=i+1u;return BLT_ERR_HW;
    }
    if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    rc=blt_demo_queue_configure(NULL,NULL);if(rc!=BLT_OK)return rc;
    app_affine_selftest_stage=4;app_affine_selftest_result=1;return BLT_OK;
}

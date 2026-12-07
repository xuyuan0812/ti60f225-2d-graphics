#include "../unit11/game/advanced_dev/d04/src/d13/d10/bullet_patterns.h"
volatile uint32_t app_model_selftest_stage,app_model_selftest_result,app_model_bad_pixel;
volatile uint64_t app_model_cpu_ticks,app_model_gpu_ticks;
static blt_result_t model_bench_submit(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    (void)unused;(void)sources;(void)service;
    blt_result_t rc=queue_bench_submit((QueueBenchJob *)(void *)jobs,count);
    if(rc==BLT_OK)demo9_from_device();
    return rc;
}
/* Compare the real queued sampler with the existing CPU rotation on all pixels.
 * Scanout and game clocks are still disabled; these are never game frames. */
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_model_renderer(void)
{
    if(!(mmio_read(0,BLT_REG_CAPS)&128u))return BLT_OK;
    app_model_selftest_stage=1;
    blt_demo_cpu_backend_t cpu={0};blt_demo_backend_t backend;
    blt_demo_cpu_region_t regions[2]={{DEMO9_FRAME_A,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640u*480u},
                                    {DEMO9_FRAME_B,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,640u*480u}};
    blt_result_t rc=blt_demo_cpu_backend_init(&cpu,regions,2,&backend);
    if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_configure(model_bench_submit,NULL);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_enable_affine(true);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_enable_model(true);if(rc!=BLT_OK)return rc;
    for(unsigned side=0;side<2;side++){
        rc=blt_cpu_fill(regions[side].pixels,640,0,0,640,480,0x0841);if(rc!=BLT_OK)return rc;
    }
    const target_game_sprite_t *art[3]={&target_bullet_needle_art,&target_bullet_teardrop_art,&target_shot_chevron_art};
    uint64_t began=demo9_ticks();
    for(unsigned k=0;k<400;k++){
        float x=k<12?192.5f:(float)((k*37u)%416u)-15.5f;
        float y=k<12?224.5f:(float)((k*17u)%480u)-15.5f;
        double degrees=k<12?(double)(k%4)*90.0:(double)k*37.15625-720.0;
        if(k>=200){float angle=((int)k-300)/32.0f;rb_vector_exact(angle,1.0f);
            degrees=-90.0-(double)angle*(180.0/3.14159265358979323846264338327950288);}
        rc=target_game_sprite_rotated(&backend,DEMO9_FRAME_A,art[k%3],x,y,degrees);
        if(rc!=BLT_OK)return rc;
    }
    app_model_cpu_ticks=demo9_ticks()-began;app_model_selftest_stage=2;
    const blt_demo_backend_t *queued;
    uint32_t model_before=blt_queue_model_instances;
    began=demo9_ticks();rc=blt_demo_queue_begin(&backend,DEMO9_FRAME_B,&queued);if(rc!=BLT_OK)return rc;
    unsigned pixel_configured=target_affine_pixel_enabled;
    for(unsigned k=0;k<400;k++){
        /* Keep same-slot overwrite/barrier coverage, then exercise the lookup. */
        target_affine_pixel_enabled=k<264?0:pixel_configured;
        float x=k<12?192.5f:(float)((k*37u)%416u)-15.5f;
        float y=k<12?224.5f:(float)((k*17u)%480u)-15.5f;
        double degrees=k<12?(double)(k%4)*90.0:(double)k*37.15625-720.0;
        if(k>=200&&target_affine_mixed_enabled){
            target_game_rotated_model_t items[8];
            for(unsigned j=0;j<8;j++){
                unsigned n=k+j;items[j]=(target_game_rotated_model_t){(float)((n*37u)%416u)-15.5f,
                    (float)((n*17u)%480u)-15.5f,((int)n-300)/32.0f,n%7,n%3};
            }
            unsigned first=0;
            while(first<8){
                unsigned consumed=0;rc=target_game_rotated_models(queued,DEMO9_FRAME_B,items+first,8-first,&consumed);
                first+=consumed;if(rc==BLT_OK)break;
                if(rc!=BLT_ERR_UNSUPPORTED)return rc;
                const target_game_rotated_model_t *r=&items[first++];
                rc=target_game_sprite_rotated_bullet(queued,DEMO9_FRAME_B,art[r->art],r->x,r->y,r->angle,r->slot);
                if(rc!=BLT_OK)return rc;
            }
            k+=7;
        }
        else if(k>=200)rc=target_game_sprite_rotated_bullet(queued,DEMO9_FRAME_B,art[k%3],x,y,((int)k-300)/32.0f,k%7);
        else rc=target_game_sprite_rotated(queued,DEMO9_FRAME_B,art[k%3],x,y,degrees);
        if(rc!=BLT_OK)return rc;
    }
    target_affine_pixel_enabled=pixel_configured;
    rc=blt_demo_queue_finish(false);if(rc!=BLT_OK)return rc;
    if(blt_queue_model_instances-model_before<16u)return BLT_ERR_HW;
    app_model_gpu_ticks=demo9_ticks()-began;app_model_selftest_stage=3;
    demo9_from_device();
    for(unsigned i=0;i<640u*480u;i++)if(PIXEL(DEMO9_FRAME_A+2u*i)!=PIXEL(DEMO9_FRAME_B+2u*i)){
        app_model_bad_pixel=i+1u;return BLT_ERR_HW;
    }
    if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    rc=blt_demo_queue_configure(NULL,NULL);if(rc!=BLT_OK)return rc;
    app_model_selftest_stage=4;app_model_selftest_result=1;return BLT_OK;
}

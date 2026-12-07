#include "target_laser_mask_geometry.h"
volatile uint32_t app_laser_mask_selftest_stage,app_laser_mask_selftest_result,app_laser_mask_bad_pixel;
volatile uint32_t app_laser_vertex_selftest_stage,app_laser_vertex_selftest_result,app_laser_vertex_bad_pixel;
volatile uint64_t app_laser_mask_cpu_ticks,app_laser_mask_gpu_ticks;
static blt_result_t laser_mask_bench_submit(void *unused,const blt_demo_job_t *jobs,
    const blt_pixel_t *const *sources,unsigned count,bool service)
{
    (void)unused;(void)sources;(void)service;
    const LaserRasterGeometry *geometry;unsigned beams;
    blt_result_t rc=blt_demo_queue_laser_pending(&geometry,&beams);if(rc!=BLT_OK)return rc;
    rc=native_laser_mask_preflight(geometry,beams,false);if(rc!=BLT_OK)return rc;
    rc=queue_bench_submit((QueueBenchJob *)(void *)jobs,count);
    if(rc==BLT_OK)demo9_from_device();
    return rc;
}
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_laser_mask_renderer_mode(bool vertices)
{
    if(!(mmio_read(0,BLT_REG_CAPS)&1024u))return BLT_OK;
    if(app_alias_selftest_result!=1)return BLT_ERR_HW;
    volatile uint32_t *stage=vertices?&app_laser_vertex_selftest_stage:&app_laser_mask_selftest_stage;
    volatile uint32_t *result=vertices?&app_laser_vertex_selftest_result:&app_laser_mask_selftest_result;
    volatile uint32_t *bad_pixel=vertices?&app_laser_vertex_bad_pixel:&app_laser_mask_bad_pixel;
    *stage=1;
    blt_result_t rc=qualify_asset_read_alias();if(rc!=BLT_OK)return rc;
    blt_demo_cpu_backend_t cpu={0};blt_demo_backend_t backend;
    blt_demo_cpu_region_t regions[2]={{DEMO9_FRAME_A,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640u*480u},
                                    {DEMO9_FRAME_B,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,640u*480u}};
    rc=blt_demo_cpu_backend_init(&cpu,regions,2,&backend);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_configure(laser_mask_bench_submit,NULL);if(rc!=BLT_OK)return rc;
    rc=blt_demo_queue_enable_laser_mask(true);if(rc!=BLT_OK)return rc;
    if(vertices){rc=blt_demo_queue_enable_laser_vertices(true);if(rc!=BLT_OK)return rc;}
    for(unsigned pass=0;pass<4;pass++){
        uint32_t original=pass%2?DEMO9_FRAME_B:DEMO9_FRAME_A,device=pass%2?DEMO9_FRAME_A:DEMO9_FRAME_B;
        for(unsigned side=0;side<2;side++){
            rc=blt_cpu_fill(regions[side].pixels,640,0,0,640,480,0x0841);if(rc!=BLT_OK)return rc;
        }
        const blt_demo_backend_t *queued;
        uint32_t beams_before=blt_queue_laser_instances,exceptions_before=app_laser_fixed_exceptions;
        rc=blt_demo_queue_begin(&backend,device,&queued);if(rc!=BLT_OK)return rc;
        uint64_t cpu_ticks=0,began;
        for(unsigned k=0;k<67;k++){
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
            if(k>=65){
                double right=k==65?80.0:91.0;
                vertex[0]=(LaserRasterPoint){20.001,0};vertex[1]=(LaserRasterPoint){right,0};
                vertex[2]=(LaserRasterPoint){right,448};vertex[3]=(LaserRasterPoint){20.001,448};
                if(vertices)vertex[3].x+=1e-9; /* force shared-word sparse patches */
            }
            if(vertices){
                memset(geometry.word,0xa5,sizeof geometry.word);
                memcpy(geometry.vertex,vertex,sizeof vertex);
            }else if(!lm_prepare(vertex,&geometry))return BLT_ERR_GEOMETRY;
            if(k>=65&&!vertices){
                /* Omit an optional constant certificate to force adjacent
                 * ambiguous spans that share mask words. Original vertices and
                 * exact Q remain valid; this exercises CPU OR/fence ordering. */
                int64_t q=(int64_t)(20.001*4294967296.0);uint32_t *edge=geometry.word+18;
                edge[0]=(uint32_t)q;edge[1]=(uint32_t)((uint64_t)q>>32);edge[2]=edge[3]=0;edge[5]=2;
            }
            uint16_t color=k<33?0x7ff0:k<64?0xf81f:0x8001;
            began=demo9_ticks();
            for(unsigned y=0;y<448;y++){
                uint32_t span=target_laser_exact_span(&geometry,y);unsigned left=span&511u,right=span>>9;
                if(right>left){rc=backend.fill(backend.ctx,original+2u*((y+16u)*640u+left+128u),640,(uint16_t)(right-left),1,color,1);if(rc!=BLT_OK)return rc;}
            }
            cpu_ticks+=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
            began=demo9_ticks();rc=blt_demo_queue_laser(queued,device,&geometry,color);
            app_laser_mask_gpu_ticks+=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
            if(k==16||k==48){
                /* Interleaved legacy work is visible between laser batches. */
                rc=backend.fill(backend.ctx,original+2u*(128u+200u*640u),640,57,3,0x07e0,1);if(rc!=BLT_OK)return rc;
                rc=queued->fill(queued->ctx,device+2u*(128u+200u*640u),640,57,3,0x07e0,1);if(rc!=BLT_OK)return rc;
            }
        }
        app_laser_mask_cpu_ticks+=cpu_ticks;*stage=2;
        began=demo9_ticks();rc=blt_demo_queue_finish(false);app_laser_mask_gpu_ticks+=demo9_ticks()-began;
        if(rc!=BLT_OK)return rc;
        if(blt_queue_laser_instances-beams_before!=67||app_laser_fixed_exceptions==exceptions_before)return BLT_ERR_HW;
        *stage=3;demo9_from_device();
        for(unsigned i=0;i<640u*480u;i++)if(PIXEL(original+2u*i)!=PIXEL(device+2u*i)){
            *bad_pixel=1u+pass*640u*480u+i;return BLT_ERR_HW;
        }
        if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    }
    rc=blt_demo_queue_configure(NULL,NULL);if(rc!=BLT_OK)return rc;
    *stage=4;*result=1;return BLT_OK;
}
static blt_result_t qualify_laser_mask_renderer(void)
{return qualify_laser_mask_renderer_mode(false);}
static blt_result_t qualify_laser_vertex_renderer(void)
{
    if((mmio_read(0,BLT_REG_CAPS)&3072u)!=3072u)return BLT_OK;
    return qualify_laser_mask_renderer_mode(true);
}

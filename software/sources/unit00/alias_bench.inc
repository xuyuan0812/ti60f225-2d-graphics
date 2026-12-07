volatile uint32_t app_alias_selftest_stage,app_alias_selftest_result,app_alias_bad_pixel,app_alias_stale_cached;
static blt_result_t qualify_frame_read_alias(void)
{
    if(!(mmio_read(0,BLT_REG_CAPS)&256u))return BLT_OK;
    app_alias_selftest_stage=1;
    const uint32_t frames[2]={DEMO9_FRAME_A,DEMO9_FRAME_B};
    const uint16_t colors[4]={0x7ff0,0x8000,0xf81f,0x0001};
    _Alignas(64) QueueBenchJob jobs[2];
    for(unsigned pass=0;pass<4;pass++){
        for(unsigned side=0;side<2;side++){
            blt_result_t rc=blt_cpu_fill((blt_pixel_t *)(uintptr_t)frames[side],640,0,0,640,480,0x1357);
            if(rc!=BLT_OK)return rc;
        }
        demo9_from_device();
        /* Explicitly warm ordinary cached addresses before the DMA writes. */
        volatile uint32_t warm=PIXEL(frames[0])+PIXEL(frames[1]);(void)warm;
        for(unsigned side=0;side<2;side++)queue_bench_job(jobs+side,1,0,frames[side],640,480,0,640,colors[(pass+side)%4]);
        blt_result_t rc=queue_bench_submit(jobs,2);if(rc!=BLT_OK)return rc;
        demo9_to_device(); /* Deliberately no data-cache invalidation here. */
        app_alias_selftest_stage=2;
        for(unsigned side=0;side<2;side++){
            if(PIXEL(frames[side])==0x1357)++app_alias_stale_cached;
            const volatile uint16_t *read=(const volatile uint16_t *)(uintptr_t)(frames[side]|UINT32_C(0x80000000));
            for(unsigned i=0;i<640u*480u;i++)if(read[i]!=colors[(pass+side)%4]){
                app_alias_bad_pixel=1u+side*640u*480u+i;return BLT_ERR_HW;
            }
            /* A cached partial-pixel write must also reach the uncached view. */
            for(unsigned i=0;i<64;i++)PIXEL(frames[side]+2u*i)=(uint16_t)(i*257u+pass);
            demo9_to_device();
            for(unsigned i=0;i<64;i++)if(read[i]!=(uint16_t)(i*257u+pass))return BLT_ERR_HW;
        }
    }
    app_alias_selftest_stage=3;
    if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
    app_alias_selftest_stage=4;app_alias_selftest_result=1;return BLT_OK;
}

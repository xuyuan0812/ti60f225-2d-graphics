volatile uint32_t app_laser_mask_patched_words;
static blt_result_t native_laser_mask_preflight(const LaserRasterGeometry *geometry,unsigned count,bool service)
{
    if(!count)return BLT_OK;
    if(!geometry)return BLT_ERR_NULL;
    if(count>1024||((uintptr_t)geometry&31u))return BLT_ERR_GEOMETRY;
    bool vertices=blt_demo_queue_laser_vertices_enabled();
    if(vertices){
        if((mmio_read(0,BLT_REG_CAPS)&3072u)!=3072u)return BLT_ERR_UNSUPPORTED;
#if defined(__riscv) && defined(__riscv_flen)
        unsigned mode;__asm__ volatile("frrm %0":"=r"(mode));if(mode)return BLT_ERR_UNSUPPORTED;
#endif
    }
    if(mmio_read(0,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR))return BLT_ERR_BUSY;
    mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);
    mmio_write(0,BLT_REG_CMD,vertices?13u:12u);
    mmio_write(0,BLT_REG_SRC_ADDR,(uint32_t)(uintptr_t)geometry);
    mmio_write(0,BLT_REG_DST_ADDR,LASER_SPAN_BASE);
    mmio_write(0,BLT_REG_RECT_SIZE,UINT32_C(0x10000)|count);
    demo9_to_device();
    uint64_t began=demo9_ticks();mmio_write(0,BLT_REG_CTRL,BLT_CTRL_START);
    blt_result_t wait_result=native_gpu_wait(began,service,false);
    if(wait_result!=BLT_OK)return wait_result;
    app_laser_preflight_ticks+=demo9_ticks()-began;
    began=demo9_ticks();demo9_to_device();
    const volatile uint32_t *aux=(const volatile uint32_t *)(uintptr_t)(LASER_AUX_BASE|UINT32_C(0x80000000));
    unsigned exceptions=aux[0];
    if(exceptions>count*448u)return BLT_ERR_GEOMETRY;
    for(unsigned k=0;k<exceptions;k++){
        uint32_t index=aux[16u+k];unsigned beam=index>>9,row=index&511u;
        if(beam>=count||row>=448)return BLT_ERR_GEOMETRY;
        uint32_t control=geometry[beam].word[32];
        if(control&~UINT32_C(0x13f))return BLT_ERR_GEOMETRY;
        uint32_t span=target_laser_exact_span(geometry+beam,row);
        unsigned left=span&511u,right=(span>>9)&511u;if(right<=left)continue;
        uint32_t base=LASER_SPAN_BASE+(control&63u)*UINT32_C(0x5400)+row*48u;
        unsigned first=left/32u,last=(right-1u)/32u;bool changed=false;
        for(unsigned word=first;word<=last;word++){
            uint32_t bits=(word==first?UINT32_MAX<<(left%32u):UINT32_MAX)&
                (word==last?UINT32_MAX>>(31u-(right-1u)%32u):UINT32_MAX);
            uint32_t address=base+word*4u,value=REG(address|UINT32_C(0x80000000));
            if((value&bits)!=bits){REG(address)=value|bits;changed=true;++app_laser_mask_patched_words;}
        }
        /* The next exception can touch this same word through the uncached
         * alias. Complete write-through stores before that alias read. */
        if(changed)demo9_to_device();
    }
    demo9_to_device();
    app_laser_fixup_ticks+=demo9_ticks()-began;
    ++app_laser_preflight_calls;app_laser_preflight_beams+=count;app_laser_fixed_exceptions+=exceptions;
    return BLT_OK;
}

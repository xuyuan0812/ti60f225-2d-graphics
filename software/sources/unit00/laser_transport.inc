#include "target_laser_edges.h"
#define LASER_SPAN_BASE UINT32_C(0x02800000)
#define LASER_AUX_BASE UINT32_C(0x02a00000)
volatile uint32_t app_laser_preflight_calls,app_laser_preflight_beams,app_laser_fixed_exceptions;
volatile uint64_t app_laser_preflight_ticks,app_laser_fixup_ticks;
/* Both passes own only immutable queue storage and the already owned backframe.
 * Preflight never writes a frame. The CPU reads just its sparse exception list
 * through the qualified uncached asset alias, then patches canonical spans. */
static blt_result_t native_laser_preflight(const LaserRasterGeometry *geometry,unsigned count,bool service)
{
    if(!count)return BLT_OK;
    if(!geometry)return BLT_ERR_NULL;
    if(count>1024||((uintptr_t)geometry&31u))return BLT_ERR_GEOMETRY;
    if(mmio_read(0,BLT_REG_STATUS)&(BLT_STATUS_BUSY|BLT_STATUS_ERROR))return BLT_ERR_BUSY;
    mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);
    mmio_write(0,BLT_REG_CMD,10);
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
        REG(LASER_SPAN_BASE+row*4096u+beam*4u)=target_laser_exact_span(geometry+beam,row);
    }
    demo9_to_device();
    app_laser_fixup_ticks+=demo9_ticks()-began;
    ++app_laser_preflight_calls;app_laser_preflight_beams+=count;app_laser_fixed_exceptions+=exceptions;
    return BLT_OK;
}

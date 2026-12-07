#ifndef FOCUS_ALPHA_CANDIDATE_H
#define FOCUS_ALPHA_CANDIDATE_H
#include "target_marker_raster.h"
#include "bitblt_driver.h"
#define FA_KEY 0xf81fu
#define FA_RING 0xffffu
#define FA_PITCH 18u
#define FA_PIXELS (18u*17u)
/* Focus geometry, pixel formats and renderer interface. */
typedef struct {
 uint16_t pixels[FA_PIXELS];
 uint16_t sx,sy,width,height; uint32_t destination;
 uint8_t alpha; int visible;
} FocusAlphaTile;
typedef struct {
 bool enabled, frozen, busy;
 uint32_t staging_address; volatile uint16_t *staging;
 /* Caller checks exclusive backbuffer/current display/DDR/ownership. */
 blt_result_t (*health)(void *,uint32_t);
 blt_result_t (*publish)(void *); /* The caller supplies DMA buffer visibility. */
 blt_result_t (*finish)(void *,blt_result_t);
 void *ctx;
} FocusAlphaPort;
blt_result_t focus_alpha_prepare(const TargetMarkerTables *,const TargetMarkerView *,uint32_t,FocusAlphaTile *);
blt_result_t focus_alpha_submit(FocusAlphaPort *,const FocusAlphaTile *);
uint16_t focus_alpha_reference(uint16_t,uint16_t,uint8_t);
#endif

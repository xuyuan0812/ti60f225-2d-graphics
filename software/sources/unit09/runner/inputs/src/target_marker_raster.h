#ifndef TARGET_MARKER_RASTER_H
#define TARGET_MARKER_RASTER_H
#include <stddef.h>
#include "bitblt_demo_backends.h" /* Select the extended marker interface before sibling headers. */
#include "target_game_sprite.h"
#define TARGET_MARKER_SIDE 17
#define TARGET_MARKER_BYTES (17*17*4)
typedef struct {const uint8_t *focus,*hurt;size_t focus_bytes,hurt_bytes;} TargetMarkerTables;
typedef struct {float x,y,half;int geometry_valid,can_kill;unsigned alpha8;} TargetMarkerView;
blt_result_t target_marker_layers(const TargetMarkerTables *,const TargetMarkerView *,
    uint8_t *,uint8_t *,int *,int *);
blt_result_t target_marker_draw(const blt_demo_backend_t *,uint32_t,
    const TargetMarkerTables *,const TargetMarkerView *);
extern const TargetMarkerTables target_marker_tables;
#endif

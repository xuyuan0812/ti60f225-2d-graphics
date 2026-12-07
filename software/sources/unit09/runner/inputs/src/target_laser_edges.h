#ifndef TARGET_LASER_EDGES_H
#define TARGET_LASER_EDGES_H
#include <stdint.h>
#include <stdbool.h>
typedef struct LaserRasterPoint {double x,y;} LaserRasterPoint;
/* Four edges, six words each: signedQ32.32 first intersection and step,
 * {exclusiveEnd,firstRow}, side2=left/4=right. Words24..37 flag vertex rows;
 * 38..39 are zero. Exact original vertices remain available for ambiguous rows.
 * 160B geometry and 64B vertices; every object stays32B aligned in an arena. */
typedef struct LaserRasterGeometry {uint32_t word[40];LaserRasterPoint vertex[4];} LaserRasterGeometry;
_Static_assert(sizeof(LaserRasterGeometry)==224,"laser geometry layout");
#define LASER_ROW_UNCERTAIN 1u
#define LASER_ROW_LEFT 2u
#define LASER_ROW_RIGHT 4u
#define LASER_ROW_OFFSCREEN 8u
/* 0.001 raster policy and a wider0.0001px arithmetic interval. */
#define LASER_Q_TOLERANCE UINT32_C(4294967)
#define LASER_Q_ERROR UINT32_C(429497)
/* Original double row policy, used only for preflight exceptions. */
uint32_t target_laser_exact_span(const LaserRasterGeometry *,unsigned);
bool target_laser_prepare_geometry(const LaserRasterPoint [4],LaserRasterGeometry *);
void target_laser_basis_open(void);
#endif

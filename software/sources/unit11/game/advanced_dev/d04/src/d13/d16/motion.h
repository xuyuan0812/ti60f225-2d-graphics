#ifndef REFERENCE_ENEMY_MOTION_H
#define REFERENCE_ENEMY_MOTION_H
#include <stdint.h>
/* Independent semantic model; unit-rate ticks, bounds disabled. Not an ECL VM. */
typedef struct { float x, y; } rm_vec;
typedef enum { RM_COAST, RM_POLAR, RM_INTERPOLATED, RM_ORBIT } rm_mode;
typedef struct {
    rm_vec position, world, offset, velocity, previous, last_displacement;
    rm_vec origin, delta;
    float angle, speed, acceleration, angular_velocity;
    float orbit_angle, orbit_radius, radial_velocity, orbit_angular_velocity;
    int32_t duration, remaining;
    unsigned easing, mirrored;
    rm_mode mode;
} rm_motion;
/* All mutators reject nonfinite/out-of-domain inputs without changing state.
   Safe duration domain: 1..2^24 (exactly representable binary32 integers).
   Zero/negative MOVE_IN_DIRECTION means unbounded polar, as in source.
   Zero/negative MOVE_TO is rejected, not silently divided by zero. */
int rm_init(rm_motion *m, rm_vec position, rm_vec offset, unsigned mirror);
int rm_move_to(rm_motion *m, int32_t duration, unsigned easing, rm_vec target);
int rm_move_direction(rm_motion *m, int32_t duration, unsigned easing, float angle, float speed);
int rm_set_polar(rm_motion *m, float angle, float speed);
int rm_set_acceleration(rm_motion *m, float acceleration, float angular_velocity);
int rm_adjust_delta(rm_motion *m, rm_vec adjustment);
int rm_orbit(rm_motion *m, int32_t duration, rm_vec origin, float angle,
             float radius, float angular_velocity, float radial_velocity);
/* Scripts run before this call. skip_integration models skipMovement, not pause.
   Entire tick is transactional if arithmetic overflows. */
int rm_tick(rm_motion *m, int skip_integration);
/* Isolated movement-only Sub1/Sub3 profile. Tick must start at zero and advance
   sequentially; host owns death/out-of-bounds. Does not spawn/fire/terminate. */
int rm_sub1_sub3_mother_tick(rm_motion *m, uint32_t local_tick);
#endif

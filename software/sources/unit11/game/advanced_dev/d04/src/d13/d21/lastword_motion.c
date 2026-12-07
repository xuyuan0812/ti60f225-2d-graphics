#include "lastword_clock.h"
#include <float.h>
#include <math.h>
#include <string.h>
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && sizeof(float) == 4,
               "binary32 float is required");
#define RM_MAX_DURATION 16777216
#define PI 3.14159265358979323846f
static int vec_ok(rm_vec v) { return isfinite(v.x) && isfinite(v.y); }
static rm_vec add(rm_vec a, rm_vec b) { return (rm_vec){a.x+b.x,a.y+b.y}; }
static rm_vec sub(rm_vec a, rm_vec b) { return (rm_vec){a.x-b.x,a.y-b.y}; }
static rm_vec scale(rm_vec a,float b) { return (rm_vec){a.x*b,a.y*b}; }
/* Wrap finite angles in radians before calling the platform math library.
   Evaluation follows the native floating-point implementation. */
static int angle_ok(float x) { return isfinite(x) && fabsf(x) <= 1000000.0f; }
static float wrap(float x) {
    float y=fmodf(x,2.0f*PI);
    if(y>PI) y-=2.0f*PI;
    if(y< -PI) y+=2.0f*PI;
    return y;
}
static int valid(const rm_motion *m) {
    return m && m->mode>=RM_COAST && m->mode<=RM_ORBIT && m->mirrored<=1 &&
      m->easing<=7 && vec_ok(m->position) && vec_ok(m->world) &&
      vec_ok(m->offset) && vec_ok(m->velocity) && vec_ok(m->previous) &&
      vec_ok(m->last_displacement) && vec_ok(m->origin) && vec_ok(m->delta) &&
      angle_ok(m->angle) && isfinite(m->speed) && isfinite(m->acceleration) &&
      angle_ok(m->angular_velocity) && angle_ok(m->orbit_angle) &&
      isfinite(m->orbit_radius) && isfinite(m->radial_velocity) &&
      angle_ok(m->orbit_angular_velocity) && m->duration>=0 &&
      m->duration<=RM_MAX_DURATION && m->remaining>=0 &&
      m->remaining<=m->duration &&
      (m->mode!=RM_INTERPOLATED || (m->duration>0 && m->remaining>=0));
}
static float ease(float p,unsigned mode) {
    float q=1.0f-p;
    switch(mode) {
      case 1:return p*p; case 2:return p*p*p; case 3:return p*p*p*p;
      case 4:return 1.0f-q*q; case 5:return 1.0f-q*q*q; case 6:return 1.0f-q*q*q*q;
      default:return p;
    }
}
int rwc_motion_tick(rm_motion *m,float *remaining_fraction,float dt,int skip_integration) {
    if(!valid(m) || !remaining_fraction || !isfinite(*remaining_fraction) ||
       *remaining_fraction<0 || *remaining_fraction>=1 ||
       !(dt==0 || dt==.25f || dt==.5f || dt==1.f/3.f || dt==1)) return 0;
    if(dt==1 && *remaining_fraction==0) return rm_tick(m,skip_integration);
    float f=*remaining_fraction;
    rm_motion n=*m;
    if(n.mode==RM_INTERPOLATED) {
        if(!rwc_dec_parts_i32(&n.remaining,&f,1,dt)) return 0;
        float p=1.0f-rwc_value(n.remaining,f)/(float)n.duration;
        if(p<0.0f) p=0.0f;
        n.velocity=sub(add(n.origin,scale(n.delta,ease(p,n.easing))),n.position);
        if(n.mirrored) n.velocity.x=-n.velocity.x;
        n.angle=atan2f(n.velocity.y,n.velocity.x);
        if(n.remaining<=0) {
            n.mode=RM_COAST; n.position=add(n.origin,n.delta);
            n.velocity=(rm_vec){0,0};
        }
    } else if(n.mode==RM_POLAR) {
        n.angle=wrap(n.angle+dt*n.angular_velocity);
        n.speed+=dt*n.acceleration;
        n.velocity=(rm_vec){cosf(n.angle)*n.speed,sinf(n.angle)*n.speed};
        if(n.duration>0) { if(!rwc_dec_parts_i32(&n.remaining,&f,1,dt)) return 0; if(n.remaining<=0) n.mode=RM_COAST; }
    } else if(n.mode==RM_ORBIT) {
        n.orbit_angle=wrap(n.orbit_angle+dt*n.orbit_angular_velocity);
        n.orbit_radius+=dt*n.radial_velocity;
        rm_vec d={cosf(n.orbit_angle)*n.orbit_radius,sinf(n.orbit_angle)*n.orbit_radius};
        n.velocity=sub(add(d,n.origin),n.position);
        n.angle=atan2f(n.velocity.y,n.velocity.x); if(n.duration>0) { if(!rwc_dec_parts_i32(&n.remaining,&f,1,dt)) return 0; if(n.remaining<=0) n.mode=RM_COAST; }
    }
    if(!skip_integration) {
        n.last_displacement=sub(n.position,n.previous); n.previous=n.position;
        n.position.x+=n.mirrored?-(dt*n.velocity.x):dt*n.velocity.x;
        n.position.y+=dt*n.velocity.y;
        n.world=add(n.position,n.offset);
    }
    if(!valid(&n)) return 0;
    *m=n; *remaining_fraction=f; return 1;
}

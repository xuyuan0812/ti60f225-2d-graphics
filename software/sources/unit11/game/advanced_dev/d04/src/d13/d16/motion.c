#include "motion.h"
#include <float.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && sizeof(float) == 4,
               "binary32 float is required");
#define RM_MAX_DURATION 16777216
#define PI 3.14159265358979323846f
/* Exact memoization for repeated polar velocity, under this runtime's fixed
 * soft-float rounding. Keys preserve every angle/speed bit; no quantization. */
typedef struct {uint32_t angle,speed;rm_vec velocity;unsigned valid;} PolarCache;
static PolarCache *polar_cache;
static unsigned polar_cache_attempted;
volatile unsigned target_polar_cache_hits,target_polar_cache_misses;
static rm_vec polar_velocity(float angle,float speed){
    if(!polar_cache_attempted){polar_cache_attempted=1;polar_cache=calloc(64,sizeof *polar_cache);}
    union {float f;uint32_t u;} a={.f=angle},s={.f=speed};
    uint32_t key=a.u^(s.u*UINT32_C(0x9e3779b9));key^=key>>16;
    key*=UINT32_C(0x7feb352d);key^=key>>15;
    PolarCache *entry=polar_cache?&polar_cache[key&63u]:NULL;
    if(entry&&entry->valid&&entry->angle==a.u&&entry->speed==s.u){++target_polar_cache_hits;return entry->velocity;}
    rm_vec result={cosf(angle)*speed,sinf(angle)*speed};
    if(entry)*entry=(PolarCache){a.u,s.u,result,1};++target_polar_cache_misses;return result;
}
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
      (m->mode!=RM_INTERPOLATED || (m->duration>0 && m->remaining>0));
}
int rm_init(rm_motion *m,rm_vec p,rm_vec off,unsigned mirror) {
    if(!m || !vec_ok(p) || !vec_ok(off) || mirror>1) return 0;
    rm_motion n={0}; n.position=n.previous=p; n.offset=off;
    n.world=add(p,off); n.mirrored=mirror;
    if(!valid(&n)) return 0;
    *m=n; return 1;
}
static int segment(rm_motion *m,int32_t duration,unsigned easing,rm_vec origin,rm_vec delta,int clear_velocity) {
    if(!valid(m) || duration<=0 || duration>RM_MAX_DURATION || easing>7 ||
       !vec_ok(origin) || !vec_ok(delta)) return 0;
    rm_motion n=*m; n.origin=origin; n.delta=delta;
    if(n.mirrored) n.delta.x=-n.delta.x;
    if(!vec_ok(add(n.origin,n.delta))) return 0;
    n.duration=n.remaining=duration; n.easing=easing; n.mode=RM_INTERPOLATED;
    if(clear_velocity) n.velocity=(rm_vec){0,0};
    *m=n; return 1;
}
int rm_move_to(rm_motion *m,int32_t duration,unsigned easing,rm_vec target) {
    if(!valid(m) || !vec_ok(target)) return 0;
    return segment(m,duration,easing,m->position,sub(target,m->world),1);
}
int rm_set_polar(rm_motion *m,float angle,float speed) {
    if(!valid(m) || !angle_ok(angle) || !isfinite(speed)) return 0;
    m->angle=wrap(angle); m->speed=speed; m->mode=RM_POLAR;
    m->duration=m->remaining=0; return 1;
}
int rm_move_direction(rm_motion *m,int32_t duration,unsigned easing,float angle,float speed) {
    if(!valid(m) || !angle_ok(angle) || !isfinite(speed) || easing>7) return 0;
    if(duration<=0) return rm_set_polar(m,angle,speed);
    if(duration>RM_MAX_DURATION) return 0;
    float a=wrap(angle);
    /* Deliberately retain (cos*speed)*duration grouping. */
    rm_vec d={(cosf(a)*speed)*(float)duration,(sinf(a)*speed)*(float)duration};
    return segment(m,duration,easing,m->world,d,0);
}
int rm_set_acceleration(rm_motion *m,float a,float av) {
    if(!valid(m) || !isfinite(a) || !angle_ok(av)) return 0;
    m->acceleration=a; m->angular_velocity=av; m->mode=RM_POLAR; return 1;
}
int rm_adjust_delta(rm_motion *m,rm_vec adjustment) {
    if(!valid(m) || !vec_ok(adjustment)) return 0;
    rm_vec d=add(m->delta,adjustment);
    if(!vec_ok(d) || !vec_ok(add(m->origin,d))) return 0;
    m->delta=d; return 1;
}
int rm_orbit(rm_motion *m,int32_t duration,rm_vec origin,float angle,float radius,float av,float rv) {
    if(!valid(m) || duration<0 || duration>RM_MAX_DURATION || !vec_ok(origin) ||
       !angle_ok(angle) || !angle_ok(av) || !isfinite(radius) || !isfinite(rv)) return 0;
    m->origin=origin; m->orbit_angle=angle; m->orbit_radius=radius;
    m->orbit_angular_velocity=av; m->radial_velocity=rv;
    m->duration=m->remaining=duration; m->mode=RM_ORBIT; return 1;
}
static float ease(float p,unsigned mode) {
    float q=1.0f-p;
    switch(mode) {
      case 1:return p*p; case 2:return p*p*p; case 3:return p*p*p*p;
      case 4:return 1.0f-q*q; case 5:return 1.0f-q*q*q; case 6:return 1.0f-q*q*q*q;
      default:return p;
    }
}
static void expire(rm_motion *m) {
    if(m->duration>0) {
        if(m->remaining>0) --m->remaining;
        if(m->remaining==0) m->mode=RM_COAST;
    }
}
int rm_tick(rm_motion *m,int skip_integration) {
    if(!valid(m)) return 0;
    rm_motion n=*m;
    if(n.mode==RM_INTERPOLATED) {
        --n.remaining;
        float p=1.0f-(float)n.remaining/(float)n.duration;
        if(p<0.0f) p=0.0f;
        n.velocity=sub(add(n.origin,scale(n.delta,ease(p,n.easing))),n.position);
        if(n.mirrored) n.velocity.x=-n.velocity.x;
        n.angle=atan2f(n.velocity.y,n.velocity.x);
        if(n.remaining==0) {
            n.mode=RM_COAST; n.position=add(n.origin,n.delta);
            n.velocity=(rm_vec){0,0};
        }
    } else if(n.mode==RM_POLAR) {
        n.angle=wrap(n.angle+n.angular_velocity);
        n.speed+=n.acceleration;
        n.velocity=polar_velocity(n.angle,n.speed);
        expire(&n);
    } else if(n.mode==RM_ORBIT) {
        n.orbit_angle=wrap(n.orbit_angle+n.orbit_angular_velocity);
        n.orbit_radius+=n.radial_velocity;
        rm_vec d={cosf(n.orbit_angle)*n.orbit_radius,sinf(n.orbit_angle)*n.orbit_radius};
        n.velocity=sub(add(d,n.origin),n.position);
        n.angle=atan2f(n.velocity.y,n.velocity.x); expire(&n);
    }
    if(!skip_integration) {
        n.last_displacement=sub(n.position,n.previous); n.previous=n.position;
        n.position.x+=n.mirrored?-n.velocity.x:n.velocity.x;
        n.position.y+=n.velocity.y;
        n.world=add(n.position,n.offset);
    }
    if(!valid(&n)) return 0;
    *m=n; return 1;
}
int rm_sub1_sub3_mother_tick(rm_motion *m,uint32_t tick) {
    if(!valid(m)) return 0;
    rm_motion n=*m;
    if(tick==0 && !rm_move_direction(&n,60,4,1.5707963705062866f,2.200000047683716f)) return 0;
    if(tick==180 && !rm_set_polar(&n,0.39269909262657166f,0.699999988079071f)) return 0;
    if(!rm_tick(&n,0)) return 0;
    *m=n; return 1;
}

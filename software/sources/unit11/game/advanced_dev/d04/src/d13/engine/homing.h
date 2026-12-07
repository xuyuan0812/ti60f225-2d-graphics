#ifndef CAMPAIGN_HOMING_H
#define CAMPAIGN_HOMING_H
/* Reimu UpdateHomingShot, pinned third-party reconstruction 0x450320.
   Integer logical frames; caller owns scan-order tracked target snapshot. */
int campaign_homing_step(float x,float y,float tx,float ty,unsigned age,
                         int active,float *vx,float *vy,float *speed);
int campaign_homing_step_timed(float,float,float,float,unsigned,int,int,float*,float*,float*);
#endif

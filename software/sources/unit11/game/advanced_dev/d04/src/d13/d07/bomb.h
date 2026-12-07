#ifndef BOUNDARY_BOMB_H
#define BOUNDARY_BOMB_H
#include "../d15/accounting.h"
#include "../d19/fractional_clock.h"
#define BB_REGIONS 192
#define BB_CAP_ALL 7u
enum {BB_BEGIN=1,BB_ORB_RING,BB_ORB_EXPLOSION,BB_SEAL_TARGET,BB_BARRIER_SPAWN,BB_BARRIER_BREAK,BB_DAMAGE_HIT,BB_DIRECT_HIT};
typedef struct {int active,lifetime,damage,interval,cap,hits,mode;float x,y,radius,growth,width,height,angle;} BbDamage;
typedef struct {int state,cancel,damage,finish;float x,y,ox,oy,vx,vy,angle,step;} BbOrb;
typedef struct {int active,rotating,index; rfc_timer timer;float x,y,angle,radius,thickness;} BbBarrier;
typedef struct {int active,variant,duration,input_lock,item_time_orb_mode,secondary_cursor,error; rfc_timer timer; BbDamage damage[192]; RcaCancelPool cancels;BbOrb orb[16];BbBarrier barrier[4];rfc_timer secondary[2];int secondary_active[2];
 /* Native owner may share its authoritative pool; standalone API uses cancels. */
 RcaCancelPool *external_cancels;} BbState;
typedef struct {void *context;float (*random_range)(void*,float);int (*event)(void*,int,float,float);unsigned capabilities;} BbHost;
typedef struct {int key,focus,stock,window,window_max,death_pending,paused,dialogue,tampered,last_spell,spell_practice;float x,y,target_x,target_y;} BbInput;
typedef struct {int accepted,expired,stock,window,focus,invuln,gauge_delta,deathbomb;} BbOutput;
void bb_init(BbState*);
void bb_region_tick(BbState*);
void bb_damage_region_tick(BbState*);
int bb_player_update_dt(BbState*,const BbInput*,BbOutput*,const BbHost*,float);
int bb_effect_update_dt(BbState*,int,const BbHost*,float);
int bb_damage_enemy_host(BbState*,float,float,float,float,int*,const BbHost*,unsigned*);
/* Caller-proven inactive tail, preserving ascending source hit order. */
int bb_damage_enemy_host_range(BbState*,float,float,float,float,int*,const BbHost*,unsigned*,unsigned limit);
int bb_initial_death_window(int stock,int time_threshold,int spell_active);
#endif

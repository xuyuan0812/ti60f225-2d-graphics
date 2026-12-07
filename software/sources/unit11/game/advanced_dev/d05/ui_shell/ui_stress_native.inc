/* Stress objects use the ordinary road/motion and native transform driver. */
#include "../../d04/src/d13/engine/bullet_driver.h"
#include <limits.h>
#include <math.h>
static const rr_profile stress_hold_profile={.kind=RR_HOLD,.entry_duration=1,
 .retreat_tick=UINT32_MAX,.terminate_tick=UINT32_MAX,.child_tick=UINT32_MAX};
static const int stress_types[]={0,1,2,3,10,3,0};
_Static_assert(sizeof(stress_types)/sizeof(stress_types[0])==UI_STRESS_STYLE_COUNT,"stress style mapping");
static unsigned stress_serial;
void ui_stress_enemy_position(const UiStress*s,unsigned i,float*x,float*y){
 if(s->pure){*x=16.0f+(352.0f/23.0f)*(i%24u);*y=24.0f+24.0f*(i/24u);}
 else{*x=12.0f+24.0f*(i%16u);*y=24.0f+20.0f*(i/16u);}
}
static int stress_set_load(UiStress*s,unsigned load){
 while(s->enemies<load){float x,y;ui_stress_enemy_position(s,s->enemies,&x,&y);
  if(!rr_spawn(&s->world,0,(rm_vec){x,y},0,1))return 0;++s->enemies;}
 while(s->enemies>load){unsigned i=--s->enemies;if(!rr_remove(&s->world,s->world.actors[i].id,RR_SCRIPT_END))return 0;}
 return 1;
}
static int stress_reset(UiGameAdapter*a,unsigned load,int new_segment){
 UiStress*s=a->stress;unsigned pure=s->pure,style=s->style,cycles=s->cycles;
 unsigned serial=new_segment?++stress_serial:s->serial;
 if(pure){
  release_game(a);a->game=calloc(1,sizeof *a->game);if(!a->game)return 0;game_init(a->game);
  if(a->game->status==3||!a->game->bombs||!rs_init(&a->game->schedule,NULL,0,NULL,0,2))return 0;
  a->game->stress_no_player=1;a->attract=0;session_advance();
 }else if(!start_game(a,a->launch))return 0;
 a->game->stress_immunity=1;
 if(!rr_init(&s->world,&stress_hold_profile,1,10))return 0;
 s->enemies=s->tick=s->active=s->emitted=s->refused=s->limit_refused=0;
 s->pure=pure;s->style=style;s->cycles=cycles;s->serial=serial;
 for(unsigned i=0;i<s->pool_count;i++){
  rbt2_init(&s->pools[i].native);campaign_core_setup_pool(a->game,&s->pools[i].native.base);
  memset(s->pools[i].grazed,0,sizeof s->pools[i].grazed);
  memset(s->pools[i].despawn_calls,0,sizeof s->pools[i].despawn_calls);
 }
 return stress_set_load(s,load);
}
static int stress_control(void*ctx,int command){
 UiGameAdapter*a=ctx;
 if(command==0||command==3||command==6){
  ui_game_dispose(a);a->stress=calloc(1,sizeof *a->stress);if(!a->stress)return 0;
  UiStress*s=a->stress;s->pure=command==6;
  s->capacity=s->pure?UI_PURE_STRESS_BULLETS:UI_STRESS_BULLETS;
  s->pool_count=(s->capacity+RB_CAPACITY-1)/RB_CAPACITY;
  s->pools=calloc(s->pool_count,sizeof *s->pools);
  a->launch=command==3?(UiLaunch){UI_MAIN,0,205,1,6}:(UiLaunch){UI_LASTWORD_RUN,1,205,0};
  if(!s->pools||!stress_reset(a,0,1)){ui_game_dispose(a);return 0;}return 1;
 }
 UiStress*s=a->stress;if(!s)return 0;
 if(command==4||command==5){
  s->style=(s->style+UI_STRESS_STYLE_COUNT+(command==4?-1:1))%UI_STRESS_STYLE_COUNT;
  for(unsigned p=0;p<s->pool_count;p++)for(unsigned i=0;i<RB_CAPACITY;i++)
   if(s->pools[p].native.base.bullets[i].state)s->pools[p].native.base.bullets[i].type=stress_types[s->style];
  s->serial=++stress_serial;return 1;
 }
 if(command==2)return stress_reset(a,s->enemies,1);
 unsigned load=s->enemies,limit=s->pure?UI_PURE_STRESS_ENEMIES:UI_STRESS_ENEMIES;
 if(command==1){if(load>=limit){++s->limit_refused;return 1;}load+=UI_STRESS_BATCH;}
 else if(command==-1){if(!load){++s->limit_refused;return 1;}load-=UI_STRESS_BATCH;}
 else return 0;
 if(!stress_set_load(s,load))return 0;s->serial=++stress_serial;return 1;
}
typedef struct {UiStress*s;UiStressPool*p;Game*g;unsigned live;} StressVisit;
static int stress_visit(void*ctx,unsigned slot){
 StressVisit*c=ctx;rbt2_pool*p=&c->p->native;rb_bullet*b=&p->base.bullets[slot];rbt2_metrics m;
 if(!rbt2_sprite_metrics(b->type,b->color,&m))return 0;
 float w=c->s->style==UI_STRESS_LASER?8:m.width,h=c->s->style==UI_STRESS_LASER?96:m.height;
 int cull=rbt2_should_cull(p,slot,rbt2_inside_playfield(b,w,h));if(cull<0)return 0;
 if(cull){rbt2_release(p,slot);return 1;}
 int hit=campaign_core_external_collision(c->g,b,&c->p->grazed[slot],&c->p->despawn_calls[slot],c->s->pure,m.collision_x,m.collision_y,b->age);
 if(hit<0)return 0;if(hit>0)rbt2_release(p,slot);if(b->state)++c->live;return 1;
}
static int stress_step(UiStress*s,Game*g){
 unsigned active=0,indexed_pool=UINT_MAX;int result=0,index_changed=0;
 rb_pool *normal=g->lastword_stage?campaign_lastword_pool(g):&g->bullets.base;
 for(unsigned i=0;i<s->pool_count;i++)if(s->pools[i].native.base.active_count_snapshot){
  rb_index_enable(&s->pools[i].native.base);indexed_pool=i;index_changed=1;
  StressVisit visit={s,s->pools+i,g,0};
  if(campaign_bullet_step(&s->pools[i].native,1.f,0,stress_visit,&visit)!=RB_OK)goto finish;
  s->pools[i].native.base.active_count_snapshot=visit.live;active+=visit.live;
 }
 s->active=active;
 if(s->enemies){rr_step(&s->world);if(s->world.error)goto finish;}
 if(s->tick%UI_STRESS_PERIOD==0){
  const rbt_program program={.transform_sound=-1};
  rb_descriptor shot={.mode=RB_FAN,.count1=1,.count2=1,.type=stress_types[s->style],.color=0,.speed1=2.f,.speed2=2.f,.angle=1.5707963267948966f};
  for(unsigned i=0;i<s->enemies;i++){
   if(s->active>=s->capacity){s->refused+=s->enemies-i;break;}
   unsigned pool=0;while(pool<s->pool_count&&s->pools[pool].native.base.active_count_snapshot>=RB_CAPACITY)++pool;
   if(pool==s->pool_count){s->refused+=s->enemies-i;break;}
   UiStressPool*p=s->pools+pool;unsigned slot=p->native.base.cursor;
   if(indexed_pool!=pool){rb_index_enable(&p->native.base);indexed_pool=pool;index_changed=1;}
   while(p->native.base.bullets[slot].state)slot=(slot+1)%RB_CAPACITY;
   p->grazed[slot]=0;p->despawn_calls[slot]=0;
   rm_vec at=s->world.actors[i].motion.world;
   if(rbt2_emit(&p->native,&shot,&program,(rb_vec){at.x,at.y},(rb_vec){g->x,g->y},1.f)!=RB_OK)goto finish;
   ++p->native.base.active_count_snapshot;++s->active;++s->emitted;
  }
 }++s->tick;result=1;
finish:
 /* The source index has one owner. Restore the stage's exact current live
    bitmap on every exit before normal simulation/rendering can resume. */
 if(index_changed)rb_index_enable(normal);
 return result;
}

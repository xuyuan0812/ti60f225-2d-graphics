#include "boundary_damage.h"
#include "shot_facts.inc"
const BdLevel *bd_level(int focused,int power) {
 int i;
 if(power<0 || power>=999)return NULL;
 for(i=0;i<6;i++)if(power<levels[!!focused][i].upper_exclusive)return &levels[!!focused][i];
 return NULL;
}
size_t bd_spawn(BdShot pool[BD_POOL_CAPACITY],int focused,int power,int timer) {
 const BdLevel *l=bd_level(focused,power); size_t used=0; int s=0,i;
 if(!pool || !l || timer<0 || timer>=20)return 0;
 for(i=0;i<l->count;i++) {
  const BdShotSpec *p=&l->specs[i];
  if(timer%p->interval!=p->phase)continue;
  while(s<BD_POOL_CAPACITY && pool[s].state!=0)s++;
  if(s==BD_POOL_CAPACITY)break;
  pool[s].spec=p;pool[s].state=1;s++;used++;
 }
 return used;
}
int bd_contact(BdShot *s,int bombing) {
 int d;
 if(!s || s->state!=1 || !s->spec)return 0;
 if(s->spec->shot_type!=0 && s->spec->shot_type!=1)return 0;
 d=s->spec->damage;s->state=2;
 return bombing?(d/5?d/5:1):d;
}
int bd_gauge_damage(int raw,int extreme) {
 if(raw<=0)return 0;
 return extreme?(int)((int64_t)raw*106/100):raw;
}
int bd_enemy_hp_loss(int d,int damageable,int spell,int bomb_hit,
 int bomb_enabled,int attached,int timer,int boss) {
 if(d<=0 || !damageable)return 0;
 if(d>70)d=70;
 if(spell) {
  if(!bomb_hit)d=d>7?d/7:1;
  else if(bomb_enabled && !attached)d=d>2?(int)((float)d/2.5f):1;
  else d=0;
 }
 if(timer>0)d=boss?d/9:0;
 return d;
}
int bd_parent_hp_loss(int d,int bombing,int timer,int boss,int hp,int threshold) {
 int floor=threshold>0?threshold:0;
 if(bombing || d<=0 || hp<=floor)return 0;
 d/=2;
 if(timer>0)d=boss?d/9:0;
 return d>hp-floor?hp-floor:d;
}

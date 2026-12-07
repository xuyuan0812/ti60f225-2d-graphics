#include "items.h"
#include "../d26/shared_time.h"
#include <string.h>
#include <math.h>
#include <limits.h>
#include "math_pair.h"
#include "item_sincos_pair.inc"
static RiState *indexed_items;
static uint32_t item_bits[(RI_CAPACITY+31)/32];
static unsigned indexed_field_orbs;
void ri_index_enable(RiState *s){
 indexed_items=s;indexed_field_orbs=0;memset(item_bits,0,sizeof item_bits);
 if(s)for(unsigned i=0;i<RI_CAPACITY;i++)if(s->item[i].active){item_bits[i>>5]|=UINT32_C(1)<<(i&31);if(s->item[i].type==RI_TIME)++indexed_field_orbs;}
}
void ri_index_forget(RiState *s){if(indexed_items==s){indexed_items=NULL;indexed_field_orbs=0;memset(item_bits,0,sizeof item_bits);}}
unsigned ri_index_next(const RiState *s,unsigned start){
 if(!s)return RI_CAPACITY;
 if(s==indexed_items){
  while(start<RI_CAPACITY){
   unsigned word=start>>5;uint32_t bits=item_bits[word]&(UINT32_MAX<<(start&31));
   if(bits){unsigned k=bits&(UINT32_C(1)<<(start&31))?start:(word<<5)+(unsigned)__builtin_ctz(bits);
    if(k>=RI_CAPACITY)return RI_CAPACITY;
    if(s->item[k].active)return k;
    start=k+1;
   }else start=(word+1)<<5;
  }return RI_CAPACITY;
 }
 while(start<RI_CAPACITY&&!s->item[start].active)++start;
 return start;
}
uint32_t ri_index_word(const RiState *s,unsigned word){
 if(!s||word>=(RI_CAPACITY+31)/32)return 0;
 if(s==indexed_items)return item_bits[word];
 uint32_t bits=0;unsigned first=word*32;
 for(unsigned n=0;n<32&&first+n<RI_CAPACITY;n++)if(s->item[first+n].active)bits|=UINT32_C(1)<<n;
 return bits;
}
static void rank_delta(RiState*s,int n){s->subrank_delta+=n;if(s->rank_delta)s->rank_delta(s->context,n);}
static const int power_thresholds[]={8,24,48,80,128,999};
static const unsigned char drop_schedule[32]={0,0,1,0,1,0,0,0,1,1,0,0,1,1,1,0,1,0,1,0,1,0,1,0,1,0,0,1,1,1,0,0};
static int unit(RiState*s,float*out){if(!s->random||!s->random(s->context,out)||!isfinite(*out)||*out<0||*out>1){s->error=1;return 0;}return 1;}
RiParams ri_boundary_params(void){return (RiParams){10.0f,24.0f,128.0f,0.8999999761581421f,0.8999999761581421f};}
int ri_init(RiState*s,const RiParams*p,int d,int power){
 if(!s||!p||d<0||d>4||power<0||power>128||!isfinite(p->auto_speed)||p->auto_speed<=0||!isfinite(p->collection_box)||p->collection_box<=0||!isfinite(p->value_line)||!isfinite(p->movement_normal)||p->movement_normal<=0||!isfinite(p->movement_focus)||p->movement_focus<=0)return 0;
 ri_index_forget(s);memset(s,0,sizeof *s);s->head=s->tail=-1;s->params=*p;s->difficulty=d;s->power=power;
 s->point_value=(unsigned[]){60000,100000,200000,300000,300000}[d];s->completeness=RI_C_ITEM_PARAMS;return 1;
}
int ri_power_level(int p){int i=0;while(i<5&&p>=power_thresholds[i])++i;return i;}
static void remove_item(RiState*s,int k){RiItem*i=s->item+k;if(s->item_cold[k].prev>=0)s->item[s->item_cold[k].prev].next=i->next;else s->head=i->next;if(i->next>=0)s->item_cold[i->next].prev=s->item_cold[k].prev;else s->tail=s->item_cold[k].prev;i->active=0;if(s==indexed_items){item_bits[(unsigned)k>>5]&=~(UINT32_C(1)<<((unsigned)k&31));if(i->type==RI_TIME)--indexed_field_orbs;}--s->count;}
int ri_spawn(RiState*s,int type,int state,float x,float y,const RiPlayer*p){
 if(!s||!p||type<RI_CANCEL_INERT||type>10||state<0||state>5||!isfinite(x)||!isfinite(y)){if(s)s->error=1;return -1;}
 if(x< -64||x>448){++s->clipped;return -1;}
 if(s->power>=128&&(type==RI_POWER_SMALL||type==RI_POWER_BIG))type=RI_POINT_SMALL;
 if(type==RI_TIME)state=RI_TIME_RISING;else if(type==RI_TIME_APEX){state=RI_TIME_RISING_APEX;type=RI_TIME;}
 for(unsigned n=0;n<RI_CAPACITY;n++){
  unsigned k=s->next_index;s->next_index=(k+1)%RI_CAPACITY;RiItem*i=s->item+k;
  if(i->active){if(type==RI_TIME){++s->clipped;return -1;}continue;}
  memset(i,0,sizeof*i);memset(&s->item_cold[k],0,sizeof s->item_cold[k]);i->active=1;if(s==indexed_items)item_bits[k>>5]|=UINT32_C(1)<<(k&31);i->x=x;i->y=y;i->vy=-2.2f;i->type=(int8_t)type;i->state=(unsigned char)state;s->item_cold[k].prev=s->tail;i->next=-1;
  if(s->tail>=0)s->item[s->tail].next=(int)k;else s->head=(int)k;s->tail=(int)k;++s->count;++s->spawned;
  /* The item is already visible to synchronous RNG and clear callbacks. */
  if(s==indexed_items&&type==RI_TIME)++indexed_field_orbs;
  if(state==RI_DEATH_SPREAD){float a,b;if(!unit(s,&a)||!unit(s,&b))return (int)k;s->item_cold[k].target_x=a*288+48;s->item_cold[k].target_y=b*192-64;s->item_cold[k].start_x=x;s->item_cold[k].start_y=y;}
  else if(state==RI_TIME_RISING||state==RI_TIME_RISING_APEX){float a,b;if(!unit(s,&a)||!unit(s,&b))return (int)k;i->vy=-2-a*.2f;i->vx=(b*2-1)*.6f;if(p->dying){i->state=RI_DEFAULT;i->vx=0;i->vy=-.9f;}}
  return (int)k;
 }
 ++s->clipped;return -1;
}
unsigned ri_field_orbs(const RiState*s){if(s==indexed_items)return indexed_field_orbs;unsigned n=0;for(int k=s->head;k>=0;k=s->item[k].next)if(s->item[k].type==RI_TIME)++n;return n;}
int ri_last_spell_threshold(int stage,int difficulty){static const int t[9][4]={{2000,2500,2700,3000},{6500,7200,7200,7200},{7500,8500,8800,8800},{9999,9999,9999,9999},{7500,8500,8500,8500},{9999,9999,9999,9999},{0,0,0,0},{0,0,0,0},{0,0,0,0}};if(stage<0||stage>=9||difficulty<0||difficulty>=4)return -1;return t[stage][difficulty];}
int ri_last_spell_state(const RiState*s,int stage,int difficulty){int t=ri_last_spell_threshold(stage,difficulty);if(!s||s->error||t<0||(s->completeness&RI_COMPLETE_ALL)!=RI_COMPLETE_ALL)return -1;return (int64_t)s->booked_orbs+s->pending_orbs+ri_field_orbs(s)>=t?2:0;}
void ri_book_orbs(RiState*s,int n){if(n>=0||s->booked_orbs>=-n){s->booked_orbs+=n;s->total_orbs+=n;if(n>0)s->point_value+=10*(unsigned)((n+(s->total_orbs&1))/2);}else s->booked_orbs=0;}
void ri_autocollect(RiState*s){for(int k=s->head;k>=0;k=s->item[k].next){RiItem*i=s->item+k;i->state=RI_AUTOCOLLECT;i->vx=0;i->vy=-.5f;}}
void ri_cancel_autocollect(RiState*s){for(int k=s->head;k>=0;k=s->item[k].next){RiItem*i=s->item+k;if(i->state==RI_AUTOCOLLECT){i->state=RI_DEFAULT;i->vx=0;i->vy=-.9f;}}}
static void convert_power(RiState*s,int except){for(int k=s->head;k>=0;k=s->item[k].next){RiItem*i=s->item+k;if(k!=except&&(i->type==RI_POWER_SMALL||i->type==RI_POWER_BIG)){if(i->vy>-.5f){i->vx=0;i->vy=-.5f;}i->type=RI_POINT_SMALL;}}}
static void extend(RiState*s){if(s->lives<8){++s->lives;rank_delta(s,200);}else if(s->bombs<8){++s->bombs;rank_delta(s,200);}}
static unsigned extend_threshold(const RiState*s){unsigned n=s->point_extends;if(s->difficulty<4){static const unsigned t[6]={100,250,500,800,1100,9999};return n<6?t[n]:(n-5)*500+9999;}static const unsigned t[3]={200,666,9999};return n<3?t[n]:99999;}
static int point_score(const RiState*s,const RiItem*i,const RiPlayer*p,int small){int base=(int)s->point_value;int v=i->y<s->params.value_line?base:base/2-(int)(i->y-s->params.value_line)*(base/1000);if(i->max_value)v=base;if(small)v/=10;v-=v%10;if(p->extreme_human)v*=2;return v;}
static void clear_bullets(RiState*s){++s->clear_bullet_requests;if(!s->clear_bullets||!s->clear_bullets(s->context))s->error=1;}
static void collect(RiState*s,int k,const RiPlayer*p){RiItem*i=s->item+k;int score=0,old=ri_power_level(s->power);++s->collected;if(i->type>=0)++s->collected_by_type[(unsigned)i->type];
 switch(i->type){
 case RI_POWER_SMALL:case RI_POWER_BIG:
  if(s->power<128){s->power+=i->type==RI_POWER_SMALL?1:8;if(s->power>=128){s->power=128;if(!p->spell_active)clear_bullets(s);convert_power(s,k);}score=10;if(ri_power_level(s->power)!=old)++s->powerups;}
  if(i->type==RI_POWER_SMALL)rank_delta(s,1);
  break;
 case RI_POWER_FULL:if(s->power<128){clear_bullets(s);convert_power(s,k);++s->powerups;}s->power=128;score=1000;break;
 case RI_POINT:score=point_score(s,i,p,0);++s->stage_point_items;++s->point_items;rank_delta(s,score>=(int)s->point_value?10:3);while(s->point_items>=extend_threshold(s)){extend(s);++s->point_extends;if(s->difficulty==4&&s->point_extends>=3)break;}break;
 case RI_POINT_SMALL:score=point_score(s,i,p,1);break;
 case RI_BOMB:if(s->bombs<8)++s->bombs;rank_delta(s,5);break;
 case RI_EXTEND:extend(s);break;
 case RI_POINT_STAR:score=p->item_time_orb_mode?100:(int)(p->graze/40)*10+300;if(score<=0)score=10;break;
 case RI_TIME:score=p->item_time_orb_mode?100:s->stage_point_items>=2000?10000:(int)(s->point_items/2)*10;if(score<100)score=100;ri_book_orbs(s,1);ri_bonus_add(s,8000);if(!s->gauge_suppression_timer)s->gauge_delta+=p->focus?111:-111;break;
 default:break;
 }
 /* GameManager stores score /10 internally; this public display-unit ledger does not. */
 s->score+=(score/10)*10;remove_item(s,k);
}
void ri_set_gauge_suppression(RiState*s,int value){s->gauge_suppression_timer=value;s->gauge_suppression_fraction=0;}
static inline int item_timer_tick(RiItem*i,float dt){
 union {float value;uint32_t bits;} fraction={.value=i->timer_fraction};
 if(dt==1&&!(fraction.bits&UINT32_C(0x7fffffff))&&i->timer!=UINT_MAX){
  i->timer++;return 1;
 }
 return rst_tick_unsigned(&i->timer,&i->timer_fraction,dt);
}
void ri_step(RiState*s,const RiPlayer*p){ri_step_dt(s,p,1);}
void ri_step_dt(RiState*s,const RiPlayer*p,float dt){if(!s||!p||s->error)return;if(!rst_rate_valid(dt)){s->error=1;return;}float speed=(p->focus?s->params.movement_focus:s->params.movement_normal)*dt;s->gauge_delta=0;s->subrank_delta=0;
 for(int k=s->head;k>=0;){RiItem*i=s->item+k;
  if(i->state==RI_DEATH_SPREAD){if(i->timer<60){float t=((float)i->timer+i->timer_fraction)/60;i->x=s->item_cold[k].target_x*t+s->item_cold[k].start_x*(1-t);i->y=s->item_cold[k].target_y*t+s->item_cold[k].start_y*(1-t);goto pickup;}if(i->timer==60){i->vx=i->vy=0;i->state=RI_DEFAULT;}goto move;}
  else if(i->state==RI_TIME_RISING){i->vy+=.05f*dt;if(i->vy>0||p->shot_timer<0)i->state=RI_AUTOCOLLECT;if(p->dying){i->state=RI_DEFAULT;i->vx=0;i->vy=-.7f;}goto move;}
  else if(i->state==RI_TIME_RISING_APEX){i->vy+=.05f*dt;i->x+=i->vx*speed;i->y+=i->vy*speed;if(i->vy>0)i->state=RI_AUTOCOLLECT;else goto done;if(p->dying){i->state=RI_DEFAULT;i->vx=0;i->vy=-.7f;}goto move;}
   else if(i->state==RI_AUTOCOLLECT||(p->y<s->params.value_line&&(s->power>=128||p->focus||p->shot_type==1||p->shot_type==6))){if(!p->dying&&!p->spawning){float a=atan2f(p->y-i->y,p->x-i->x),co,si;campaign_sincos_pair(a,&co,&si);i->vx=co*s->params.auto_speed;i->vy=si*s->params.auto_speed;i->state=RI_AUTOCOLLECT;i->x+=i->vx*dt;i->y+=i->vy*dt;goto pickup;}i->vy=-.7f;i->state=RI_DEFAULT;}
  else {i->vx=0;if(i->vy< -2.2f)i->vy=-2.2f;}
move:i->x+=i->vx*speed;i->y+=i->vy*speed;if(i->state==RI_DEFAULT&&i->y>=464){rank_delta(s,-3);++s->lost;remove_item(s,k);k=i->next;continue;}if(i->vy<3)i->vy+=.03f*speed;else i->vy=3;
pickup:if(i->state!=RI_TIME_RISING&&!p->dying&&!p->spawning&&fabsf(p->x-i->x)<=s->params.collection_box&&fabsf(p->y-i->y)<=s->params.collection_box){collect(s,k,p);if(s->error)return;k=i->next;continue;}
done:if(!item_timer_tick(i,dt)){s->error=1;return;}k=i->next;
 }
 if(s->gauge_suppression_timer!=0){if(!rst_decrement(&s->gauge_suppression_timer,&s->gauge_suppression_fraction,dt))s->error=1;if(s->gauge_suppression_timer<=0)ri_set_gauge_suppression(s,0);}
}
int ri_drop_enemy(RiState*s,int type,int power,int point,int bomb,float x,float y,const RiPlayer*p){if(type< -2||type>10||power<0||point<0){s->error=1;return 0;}if(type>=0)ri_spawn(s,type,bomb!=0,x,y,p);else if(type==-1){if(s->drop_counter%3==0){ri_spawn(s,drop_schedule[s->drop_schedule_index],bomb!=0,x,y,p);s->drop_schedule_index=(s->drop_schedule_index+1)%32;}++s->drop_counter;}
 for(int group=0;group<2;group++)for(int n=0;n<(group?point:power);n++){float a,b;if(!unit(s,&a)||!unit(s,&b))return 0;ri_spawn(s,group||s->power>=128?RI_POINT:RI_POWER_SMALL,RI_DEFAULT,x+a*128-64,y+b*128-64,p);}
 return !s->error;}
int ri_script_drop(RiState*s,int n,int points,float x,float y,const RiPlayer*p){if(n<0){s->error=1;return 0;}for(int j=0;j<n;j++){float a,b;if(!unit(s,&a)||!unit(s,&b))return 0;ri_spawn(s,points||s->power>=128?RI_POINT:j?RI_POWER_SMALL:RI_POWER_BIG,RI_DEFAULT,x+a*128-64,y+b*128-64,p);}
 return !s->error;}
int ri_stage1_drop_counts(unsigned sub,int*power,int*point){if(sub==16){*power=3;*point=5;}else if(sub==26){*power=4;*point=6;}else if(sub==33){*power=5;*point=6;}else return 0;return 1;}
int ri_capture_orbs(int limit,int remaining,int timeout_spell){if(timeout_spell)return 700;if(limit<0||remaining<0||remaining>limit)return -1;int i=limit-limit/7;if(remaining>=i)return 1000;if(remaining>=180){if(i<=180)return -1;return 900*(remaining-180)/(i-180)+100;}return 100;}
int ri_capture_reward(RiState*s,int limit,int remaining,int timeout_spell,float x,float y){int n=ri_capture_orbs(limit,remaining,timeout_spell);if(n<0||s->reward_active){s->error=1;return 0;}s->pending_orbs=n;s->reward_active=1;s->reward_timer=0;s->reward_x=x;s->reward_y=y;return 1;}
void ri_reward_tick(RiState*s,unsigned timer,const RiPlayer*p){ri_reward_tick_fraction(s,timer,0,p);}
void ri_reward_tick_fraction(RiState*s,unsigned timer,float fraction,const RiPlayer*p){if(!s->reward_active)return;s->reward_timer=timer;if(timer==130){ri_bonus_award_flush(s);s->reward_active=0;if(s->pending_orbs>0){int n=s->pending_orbs;ri_book_orbs(s,n);s->point_value+=(unsigned)n*10;s->pending_orbs=0;}return;}float d=timer<=80?16:4;s->reward_x+=(p->x-s->reward_x)/d;s->reward_y+=(p->y-s->reward_y)/d;
 if(timer>8&&s->pending_orbs>0){float a=((float)timer+fraction-10)*6.2831855f/40-1.5707964f;int n=s->pending_orbs>7?7:s->pending_orbs;float x=cosf(a)*128+s->reward_x,y=sinf(a)*128+s->reward_y;for(int j=0;j<n;j++)ri_spawn(s,RI_TIME_APEX,RI_DEFAULT,x,y,p);s->pending_orbs-=n;a+=3.1415927f;x=cosf(a)*128+s->reward_x;y=sinf(a)*128+s->reward_y;n=s->pending_orbs>7?7:s->pending_orbs;/* Source second branch intentionally loops exactly SIX, even when n !=6. */for(int j=0;j<6;j++)ri_spawn(s,RI_TIME_APEX,RI_DEFAULT,x,y,p);s->pending_orbs-=n;if(s->pending_orbs<0)s->pending_orbs=0;}}
void ri_flush_reward_on_spell_start(RiState*s){if(s->reward_active){ri_bonus_award_flush(s);s->reward_active=0;if(s->pending_orbs>0){ri_book_orbs(s,s->pending_orbs);s->pending_orbs=0;}}}
void ri_death_window_tick(RiState*s){ri_book_orbs(s,-15);}
void ri_death_commit(RiState*s,float x,float y,const RiPlayer*p){ri_book_orbs(s,s->booked_orbs>5000?-500:-s->booked_orbs/10);if(s->lives>0){s->power=s->power<=16?0:s->power-16;ri_spawn(s,RI_POWER_BIG,RI_DEATH_SPREAD,x,y,p);for(int j=0;j<5;j++)ri_spawn(s,RI_POWER_SMALL,RI_DEATH_SPREAD,x,y,p);if(s->bombs>0&&(p->shot_type==2||p->shot_type==8||p->shot_type==9))ri_spawn(s,RI_BOMB,RI_DEATH_SPREAD,x,y,p);ri_cancel_autocollect(s);}else {s->power=0;for(int j=0;j<5;j++)ri_spawn(s,RI_POWER_FULL,RI_DEATH_SPREAD,x,y,p);}rank_delta(s,-1600);}

void ri_bonus_add(RiState*s,unsigned n){if(!s||s->spell_bonus_disabled)return;s->spell_bonus_progress+=n;if(s->spell_bonus_progress>=s->spell_bonus_limit)s->spell_bonus_progress=s->spell_bonus_limit;else s->spell_bonus_counter+=n/120u;}
void ri_bonus_award_flush(RiState*s){if(s&&s->spell_bonus_pending){s->score+=(int64_t)(s->spell_bonus_award/10u)*10;s->spell_bonus_pending=0;}}

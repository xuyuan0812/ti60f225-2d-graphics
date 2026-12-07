#include "bullet_patterns.h"
#include "target_trig_pair.h"
#include "target_vector_slots.h"
#include <math.h>
#include <float.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
#ifndef __riscv
#include <fenv.h>
#endif
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24
#error Binary32 float required
#endif
#define PI 3.14159265358979323846f
#define ALLOWED 0x20fu
/* Exact double sin/cos cache. Magnitude still follows the original double
 * multiplication and binary32 rounding on every call. Changing speed does
 * not evict an otherwise identical angle. The opt-in mirror cache stores
 * positive-angle coefficients; RNE sine signs are restored before scaling. */
typedef struct {uint32_t angle,valid;} AngleTag;
typedef struct {double cosine,sine;} AngleValue;
enum {ANGLE_SETS=1024};
/* One32-byte tag set stays within a64-byte cache line. Coefficients are
 * fetched only after an exact key match. Capacity and replacement stay4-way. */
typedef struct {AngleTag tag[ANGLE_SETS][4];AngleValue value[ANGLE_SETS][4];unsigned char victim[ANGLE_SETS];} AngleCache;
static AngleCache *angle_cache;
static unsigned angle_cache_attempted;
typedef struct {uint32_t angle,seen;double cosine,sine;} VectorSlot;
static VectorSlot *vector_slots;
/* Allocate the same maximum DDR storage in OFF and ON controls. No FPGA RAM
 * changes; lifetime equals the existing exact angle cache. */
__attribute__((section(".data"))) volatile uint32_t rb_vector_slots_enabled=1;
volatile uint32_t rb_vector_slot_hits,rb_vector_slot_misses;

/* Process lifetime, outside the fixed pre-stack region. Prepare at pool
 * construction; an allocation failure uses the original exact trig calls. */
static void angle_cache_prepare(void){
 if(!angle_cache_attempted){angle_cache_attempted=1;void *p=calloc(1,sizeof *angle_cache+63u);
  if(p)angle_cache=(AngleCache *)(void*)(((uintptr_t)p+63u)&~(uintptr_t)63u);
  p=calloc(1,sizeof(*vector_slots)*RB_CAPACITY+63u);
  if(p)vector_slots=(VectorSlot *)(void*)(((uintptr_t)p+63u)&~(uintptr_t)63u);}
}
volatile uint32_t rb_vector_cache_hits,rb_vector_cache_misses;
volatile uint32_t rb_vector_symmetry_enabled=1,rb_vector_symmetry_reuses;
volatile uint32_t target_trig_interleave_enabled=1;
static int vector_default_rounding(void){
#if defined(__riscv) && defined(__riscv_flen)
 unsigned mode;__asm__ volatile("csrr %0, frm":"=r"(mode));return mode==0;
#elif defined(__riscv)
 return 1;
#else
 return fegetround()==FE_TONEAREST;
#endif
}
__attribute__((optimize("O3"))) rb_vec rb_vector_exact(float angle,float magnitude){
 union {float f;uint32_t u;} a={angle},m={magnitude};
 int memo=(a.u&UINT32_C(0x7f800000))!=UINT32_C(0x7f800000)&&
          (m.u&UINT32_C(0x7f800000))!=UINT32_C(0x7f800000)&&vector_default_rounding();
 double cosine,sine;unsigned set=0,symmetry=0,seen=1;uint32_t key=a.u;
 if(memo){
  angle_cache_prepare();memo=angle_cache!=NULL;
 }
 if(memo){
  symmetry=rb_vector_symmetry_enabled;
  if(symmetry){key&=UINT32_C(0x7fffffff);seen=1u<<(a.u>>31);}
  uint32_t h=key;h^=h>>16;h*=UINT32_C(0x85ebca6b);h^=h>>13;set=h&(ANGLE_SETS-1u);
  for(unsigned way=0;way<4;way++){
   AngleTag *entry=&angle_cache->tag[set][way];
   if(entry->valid&&entry->angle==key){
    cosine=angle_cache->value[set][way].cosine;sine=angle_cache->value[set][way].sine;++rb_vector_cache_hits;
    if(symmetry&&!(entry->valid&seen)){entry->valid|=seen;++rb_vector_symmetry_reuses;}
    goto ready;
   }
  }
 }
 union{uint32_t u;float f;} argument={key};
 target_trig_pair((double)argument.f,&cosine,&sine);++rb_vector_cache_misses;
 if(memo){unsigned way=angle_cache->victim[set]++&3u;
  angle_cache->value[set][way]=(AngleValue){cosine,sine};angle_cache->tag[set][way]=(AngleTag){key,seen};}
ready:;
 if(symmetry&&(a.u>>31))sine=-sine;
 rb_vec value={(float)(cosine*(double)magnitude),(float)(sine*(double)magnitude)};
 return value;
}
__attribute__((noinline,optimize("O3"))) int rb_vector_cached_coefficients(float angle,double*cosine,double*sine){
 if(!angle_cache||!vector_default_rounding())return 0;
 union {float f;uint32_t u;} a={angle};
 unsigned symmetry=rb_vector_symmetry_enabled;
 uint32_t key=symmetry?a.u&UINT32_C(0x7fffffff):a.u;
 uint32_t h=key;h^=h>>16;h*=UINT32_C(0x85ebca6b);h^=h>>13;
 unsigned set=h&(ANGLE_SETS-1u);
 for(unsigned way=0;way<4;way++){
  const AngleTag *entry=&angle_cache->tag[set][way];
  if(entry->valid&&entry->angle==key){*cosine=angle_cache->value[set][way].cosine;double v=angle_cache->value[set][way].sine;*sine=symmetry&&(a.u>>31)?-v:v;return 1;}
 }
 return 0;
}
/* Keep nonfinite/nonRNE/OFF/allocation-failure behavior on the original
 * function. Eligible calls use the identical canonical argument, exact trig
 * pair, signed sine restoration, double scaling and binary32 rounding. Only
 * coefficient lookup/replacement changes. */
__attribute__((optimize("O3"))) rb_vec rb_vector_slot_exact(unsigned slot,float angle,float magnitude){
 if(!rb_vector_slots_enabled||slot>=RB_CAPACITY)return rb_vector_exact(angle,magnitude);
 union {float f;uint32_t u;} a={angle},m={magnitude};
 if((a.u&UINT32_C(0x7f800000))==UINT32_C(0x7f800000)||
    (m.u&UINT32_C(0x7f800000))==UINT32_C(0x7f800000)||!vector_default_rounding())
  return rb_vector_exact(angle,magnitude);
 angle_cache_prepare();
 if(!vector_slots)return rb_vector_exact(angle,magnitude);
 unsigned symmetry=rb_vector_symmetry_enabled,seen=1;uint32_t key=a.u;
 if(symmetry){key&=UINT32_C(0x7fffffff);seen=1u<<(a.u>>31);}
 VectorSlot *entry=&vector_slots[slot];double cosine,sine;
 if(entry->seen&&entry->angle==key){
  cosine=entry->cosine;sine=entry->sine;++rb_vector_slot_hits;
  if(symmetry&&!(entry->seen&seen)){entry->seen|=seen;++rb_vector_symmetry_reuses;}
 }else{
  union{uint32_t u;float f;} argument={key};
  target_trig_pair((double)argument.f,&cosine,&sine);++rb_vector_slot_misses;
  entry->cosine=cosine;entry->sine=sine;entry->angle=key;entry->seen=seen;
 }
 if(symmetry&&(a.u>>31))sine=-sine;
 rb_vec value={(float)(cosine*(double)magnitude),(float)(sine*(double)magnitude)};
 return value;
}
__attribute__((noinline,optimize("O3"))) int rb_vector_slot_coefficients(unsigned slot,float angle,double*cosine,double*sine){
 if(rb_vector_slots_enabled&&vector_slots&&slot<RB_CAPACITY&&vector_default_rounding()){
  union {float f;uint32_t u;} a={angle};unsigned symmetry=rb_vector_symmetry_enabled;
  uint32_t key=symmetry?a.u&UINT32_C(0x7fffffff):a.u;
  const VectorSlot *entry=&vector_slots[slot];
  if(entry->seen&&entry->angle==key){*cosine=entry->cosine;double v=entry->sine;*sine=symmetry&&(a.u>>31)?-v:v;return 1;}
 }
 return rb_vector_cached_coefficients(angle,cosine,sine);
}
static rb_spawn_done readonly_spawn;
void rb_set_readonly_spawn(rb_spawn_done fn){readonly_spawn=fn;}
int rb_spawn_is_readonly(rb_spawn_done fn){return fn&&fn==readonly_spawn;}
static rb_sound noop_sound;
void rb_set_noop_sound(rb_sound fn){noop_sound=fn;}
int rb_sound_is_noop(rb_sound fn){return fn&&fn==noop_sound;}
static rb_pool *indexed_base;
static uint32_t live_slots[RB_CAPACITY/32];
int rb_index_managed(const rb_pool*p){return p&&p==indexed_base;}
void rb_index_enable(rb_pool*p){
 indexed_base=p;memset(live_slots,0,sizeof live_slots);
 if(p)for(unsigned i=0;i<RB_CAPACITY;i++)if(p->bullets[i].state)live_slots[i>>5]|=UINT32_C(1)<<(i&31);
}
void rb_index_forget(rb_pool*p){if(p==indexed_base){indexed_base=NULL;memset(live_slots,0,sizeof live_slots);}}
void rb_index_mark(rb_pool*p,unsigned i){
 if(p&&p==indexed_base&&i<RB_CAPACITY){uint32_t bit=UINT32_C(1)<<(i&31);
  if(p->bullets[i].state)live_slots[i>>5]|=bit;else live_slots[i>>5]&=~bit;
 }
}
__attribute__((always_inline)) inline unsigned rb_index_state(const rb_pool*p,unsigned i){
 if(!p||i>=RB_CAPACITY)return 0;
 if(p==indexed_base&&!(live_slots[i>>5]&(UINT32_C(1)<<(i&31))))return 0;
 return p->bullets[i].state;
}
void rb_index_capture(const rb_pool*p,uint32_t out[RB_CAPACITY/32]){
 if(p==indexed_base&&p){memcpy(out,live_slots,sizeof live_slots);return;}
 memset(out,0,sizeof live_slots);
 if(p)for(unsigned i=0;i<RB_CAPACITY;i++)if(p->bullets[i].state)out[i>>5]|=UINT32_C(1)<<(i&31);
}
__attribute__((always_inline)) inline unsigned rb_index_next(const rb_pool*p,unsigned start){
 if(!p||start>=RB_CAPACITY)return RB_CAPACITY;
 if(p==indexed_base){
  while(start<RB_CAPACITY){
   unsigned word=start>>5;uint32_t bits=live_slots[word];
   if((bits&(UINT32_C(1)<<(start&31)))&&p->bullets[start].state)return start;
   bits&=UINT32_MAX<<(start&31);
   if(bits){unsigned k=(word<<5)+(unsigned)__builtin_ctz(bits);if(p->bullets[k].state)return k;start=k+1;}
   else start=(word+1)<<5;
  }return RB_CAPACITY;
 }
 while(start<RB_CAPACITY&&!p->bullets[start].state)++start;
 return start;
}
__attribute__((always_inline)) inline unsigned rb_index_previous(const rb_pool*p,unsigned before){
 if(!p)return RB_CAPACITY;
 if(before>RB_CAPACITY)before=RB_CAPACITY;
 if(p==indexed_base){
  while(before>1){
   unsigned top=before-1,word=top>>5;uint32_t bits=live_slots[word];
   if((bits&(UINT32_C(1)<<(top&31)))&&p->bullets[top].state)return top;
   bits&=UINT32_MAX>>(31-(top&31));
   if(!word)bits&=~UINT32_C(1);
   if(bits){unsigned k=(word<<5)+31u-(unsigned)__builtin_clz(bits);if(p->bullets[k].state)return k;before=k;}
   else before=word<<5;
  }return RB_CAPACITY;
 }
 while(before>1){--before;if(p->bullets[before].state)return before;}
 return RB_CAPACITY;
}
unsigned rb_index_new_next(const rb_pool*p,const uint32_t used[RB_CAPACITY/32],unsigned start,unsigned limit){
 if(!p)return RB_CAPACITY;
 if(limit>RB_CAPACITY)limit=RB_CAPACITY;
 if(p==indexed_base){
  while(start<limit){
   unsigned word=start>>5;uint32_t bits=live_slots[word]&~used[word]&(UINT32_MAX<<(start&31));
   if(bits){unsigned k=(word<<5)+(unsigned)__builtin_ctz(bits);if(k>=limit)return limit;if(p->bullets[k].state)return k;start=k+1;}
   else start=(word+1)<<5;
  }return limit;
 }
 while(start<limit){if(!(used[start>>5]&(UINT32_C(1)<<(start&31)))&&p->bullets[start].state)return start;++start;}
 return limit;
}
static int finite_vec(rb_vec a){return isfinite(a.x)&&isfinite(a.y);}
static float norm(float a){a=fmodf(a,2.0f*PI);if(a>PI)a-=2.0f*PI;if(a< -PI)a+=2.0f*PI;return a;}
void rb_init(rb_pool *p){if(p){angle_cache_prepare();rb_index_forget(p);memset(p,0,sizeof(*p));}}
rb_rank_influence rb_initial_rank(void){rb_rank_influence r={0,0,0,0,-0.15f,0.15f};return r;}
static int scale_i(int lo,int hi,int rank){return (int)((int64_t)rank*((int64_t)hi-lo)/32+lo);}
rb_status rb_apply_rank(rb_descriptor *d,const rb_rank_influence *r,int rank,int spell){
 rb_descriptor x; int64_t n,m; float s;
 if(!d||!r||rank<0||rank>32||!isfinite(d->speed1)||!isfinite(d->speed2)||!isfinite(r->speed_low)||!isfinite(r->speed_high))return RB_BAD_INPUT;
 if(spell)return RB_OK;
 x=*d;n=(int64_t)x.count1+scale_i(r->count1_low,r->count1_high,rank);m=(int64_t)x.count2+scale_i(r->count2_low,r->count2_high,rank);
 if(n>32767||m>32767)return RB_BAD_INPUT;
 x.count1=n<1?1:(int)n;x.count2=m<1?1:(int)m;
 s=(float)rank*(r->speed_high-r->speed_low)/32.0f+r->speed_low;
 if(x.speed1!=0){x.speed1+=s;if(x.speed1<0.3f)x.speed1=0.3f;}
 x.speed2+=s/2.0f;if(x.speed2<0.3f)x.speed2=0.3f;
 if(!isfinite(s)||!isfinite(x.speed1)||!isfinite(x.speed2))return RB_BAD_INPUT;
 *d=x;return RB_OK;
}
rb_status rb_interval(int base,int rank,int *out){int64_t n;if(!out||base<0||rank<0||rank>32)return RB_BAD_INPUT;n=(int64_t)base+scale_i(base/5,-base/5,rank);if(n>INT_MAX)return RB_BAD_INPUT;*out=(int)n;return RB_OK;}
static rb_status validate(const rb_descriptor *d){
 if(!d||d->mode<RB_FAN_AIMED||d->mode>RB_RANDOM||d->count1<1||d->count2<1||d->count1>32767||d->count2>32767||d->type<0||d->type>=21||d->color<0||d->color>15)return RB_BAD_INPUT;
 if(!isfinite(d->speed1)||!isfinite(d->speed2)||!isfinite(d->angle)||!isfinite(d->angle_step))return RB_BAD_INPUT;
 if(d->flags&~ALLOWED||d->program>1)return RB_UNSUPPORTED;
 return RB_OK;
}
static int random_unit(rb_pool *p,float *u){return p->random&&p->random(p->context,u)&&isfinite(*u)&&*u>=0&&*u<1;}
rb_status rb_emit_observed(rb_pool *p,const rb_descriptor *d,rb_vec o,rb_vec target,float mult,void(*birth)(void*,rb_pool*,unsigned),void*birth_context){
 rb_status v=validate(d);float aimed;int i,j;unsigned made=0;
 if(!p)return RB_BAD_INPUT;
 if(v!=RB_OK)return p->error=v;
 if(!finite_vec(o)||!finite_vec(target)||!isfinite(mult)||mult<=0||p->cursor>=RB_CAPACITY)return p->error=RB_BAD_INPUT;
 if((d->flags&14)&&!p->spawn_done)return p->error=RB_NEEDS_HOST;
 if((d->flags&512)&&!p->sound)return p->error=RB_NEEDS_HOST;
 if(d->mode>=RB_RANDOM_ANGLE&&!p->random)return p->error=RB_NEEDS_HOST;
 if(p->active_count_snapshot>=RB_CAPACITY)return p->error=RB_POOL_CLIPPED;
 aimed=(target.x==o.x&&target.y==o.y)?PI/2.0f:atan2f(target.y-o.y,target.x-o.x);
 for(j=0;j<d->count2;j++)for(i=0;i<d->count1;i++){
  unsigned k=p->cursor,n;float a=0,s=d->speed1,u;rb_bullet b;
  for(n=0;n<RB_CAPACITY&&p->bullets[k].state;n++)k=(k+1)%RB_CAPACITY;
  if(n==RB_CAPACITY){p->clipped++;if((d->flags&512)&&p->sound)p->sound(p->context,d->spawn_sound,o.x);return p->error=RB_POOL_CLIPPED;}
  if(d->count2>1)s=d->speed1-(d->speed1-d->speed2)*(float)j/(float)d->count2;
  switch(d->mode){
   case RB_FAN_AIMED:case RB_FAN:
    a=(d->count1&1)?(float)((i+1)/2)*d->angle_step:(float)(i/2)*d->angle_step+d->angle_step*0.5f;
    if(i&1){a=-a;}
    if(d->mode==RB_FAN_AIMED){a+=aimed;}
    a+=d->angle;break;
   case RB_CIRCLE_AIMED:case RB_CIRCLE:case RB_RANDOM_SPEED:
    if(d->mode==RB_CIRCLE_AIMED)a+=aimed;
    a+=(float)i*(PI*2.0f)/(float)d->count1;a+=(float)j*d->angle_step+d->angle;
    if(d->mode==RB_RANDOM_SPEED){if(!random_unit(p,&u))return p->error=RB_BAD_INPUT;s=u*(d->speed1-d->speed2)+d->speed2;}break;
   case RB_OFFSET_AIMED:case RB_OFFSET:
    if(d->mode==RB_OFFSET_AIMED){a+=aimed;}
    a+=PI/(float)d->count1;a+=(float)i*(PI*2.0f)/(float)d->count1;a+=d->angle;break;
   case RB_RANDOM_ANGLE:case RB_RANDOM:
    if(!random_unit(p,&u)){return p->error=RB_BAD_INPUT;}
    a=u*(d->angle-d->angle_step)+d->angle_step;
    if(d->mode==RB_RANDOM){if(!random_unit(p,&u))return p->error=RB_BAD_INPUT;s=u*(d->speed1-d->speed2)+d->speed2;}break;
  }
  memset(&b,0,sizeof(b));b.position=o;b.angle=norm(a);b.speed=s;b.velocity.x=(float)cos((double)a)*(s*mult);b.velocity.y=(float)sin((double)a)*(s*mult);
  b.flags=d->flags;b.type=d->type;b.color=d->color;b.state=1;b.decel_active=(d->program==1&&(d->flags&1));
  if(d->flags&14){b.state=(d->flags&2)?2:(d->flags&4)?3:4;b.position.x-=b.velocity.x*4.0f;b.position.y-=b.velocity.y*4.0f;}
  if(!isfinite(a)||!isfinite(s)||!finite_vec(b.position)||!finite_vec(b.velocity))return p->error=RB_BAD_INPUT;
  p->bullets[k]=b;p->cursor=(k+1)%RB_CAPACITY;made++;p->emitted++;rb_index_mark(p,k);if(birth)birth(birth_context,p,k);
 }
 (void)made;if(d->flags&512)p->sound(p->context,d->spawn_sound,o.x);return p->error=RB_OK;
}
rb_status rb_emit(rb_pool *p,const rb_descriptor *d,rb_vec o,rb_vec target,float mult){
 return rb_emit_observed(p,d,o,target,mult,NULL,NULL);
}
rb_status rb_step(rb_pool *p,float mult,int freeze){
 unsigned k,count=0;if(!p||!isfinite(mult)||mult<=0)return RB_BAD_INPUT;
 for(k=0;k<RB_CAPACITY;k++){
  rb_bullet b=p->bullets[k];if(!b.state)continue;count++;
  if(b.state>1){float div=b.state==2?2.0f:b.state==3?2.5f:3.0f;int done;
   b.position.x+=b.velocity.x/div;b.position.y+=b.velocity.y/div;
   if(!p->spawn_done)return p->error=RB_NEEDS_HOST;
   done=p->spawn_done(p->context,k,&b);if(done<0)return p->error=RB_NEEDS_HOST;
   b.spawn_ticks++;if(done)b.state=1;
  }
  if(b.state==1){if(b.decel_active){if(b.decel_tick<=16){float s=b.speed+5.0f-(float)b.decel_tick*5.0f/16.0f;b.velocity.x=(float)cos((double)b.angle)*(s*mult);b.velocity.y=(float)sin((double)b.angle)*(s*mult);}else b.decel_active=0;b.decel_tick++;}
   if(!freeze){b.position.x+=b.velocity.x;b.position.y+=b.velocity.y;}
  }
  if(!finite_vec(b.position)||!finite_vec(b.velocity))return p->error=RB_BAD_INPUT;
  if(b.age==UINT32_MAX){return p->error=RB_BAD_INPUT;}
  b.age++;p->bullets[k]=b;rb_index_mark(p,k);
 }
 p->active_count_snapshot=count;return p->error=RB_OK;
}
void rb_clear_all_slots(rb_pool*p){
 if(!p)return;memset(p->bullets,0,sizeof p->bullets);
 if(p==indexed_base)memset(live_slots,0,sizeof live_slots);
}
void rb_release(rb_pool *p,unsigned k){if(p&&k<RB_CAPACITY){p->bullets[k].state=0;rb_index_mark(p,k);}}
rb_status rb_instruction(rb_shooter *s,uint32_t token,int alive,rb_dispatch fn,void *ctx){if(!s)return RB_BAD_INPUT;if(!alive)return RB_OK;if(s->deferred){s->pending_token=token;s->has_pending=1;return RB_OK;}return fn?fn(ctx,token):RB_NEEDS_HOST;}
rb_status rb_set_interval(rb_shooter *s,int base,int rank,int initial){int v;rb_status e;if(!s)return RB_BAD_INPUT;e=rb_interval(base,rank,&v);if(e)return e;if(initial<0||(v&&initial>=v))return RB_BAD_INPUT;s->interval=v;if(v)s->timer=initial;return RB_OK;}
rb_status rb_shooter_step(rb_shooter *s,int alive,rb_dispatch fn,void *ctx){rb_status e;if(!s)return RB_BAD_INPUT;if(!alive||s->interval<=0)return RB_OK;if(s->timer<0||s->timer==INT_MAX)return RB_BAD_INPUT;s->timer++;if(s->timer<s->interval)return RB_OK;if(!s->has_pending||!fn)return RB_NEEDS_HOST;e=fn(ctx,s->pending_token);s->timer=0;return e;}

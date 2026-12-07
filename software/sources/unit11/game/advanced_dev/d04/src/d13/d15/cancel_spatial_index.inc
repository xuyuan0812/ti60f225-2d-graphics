/* Conservative candidates only; selected regions keep the original FP kernel.
 * See docs/cancel_spatial_admission_proof.md for the bounded FP/edge argument. */
#if !defined(__riscv)
#include <fenv.h>
#endif
#include <float.h>
_Static_assert(sizeof(float)==4&&FLT_RADIX==2&&FLT_MANT_DIG==24&&FLT_MAX_EXP==128&&FLT_MIN_EXP==-125,"binary32 required");
_Static_assert(RCA_CANCEL_CAPACITY==192&&RCA_CANCEL_CAPACITY<=UINT8_MAX,"cell indices and count must fit");
typedef struct {uint8_t count,index[RCA_CANCEL_CAPACITY];} CancelSpatialCell;
static CancelSpatialCell cancel_spatial_cells[42];
static int cancel_spatial_ready;
volatile uint32_t rca_spatial_index_queries,rca_spatial_index_uses;
static uint32_t cancel_spatial_bits(float value){uint32_t u;memcpy(&u,&value,4);return u;}
static int cancel_spatial_coord(float value){
 uint32_t magnitude=cancel_spatial_bits(value)&UINT32_C(0x7fffffff);
 return !magnitude||(magnitude>=UINT32_C(0x33800000)&&magnitude<=UINT32_C(0x45800000));
}
/* Only called after bounded-coordinate admission; shifts are never negative. */
static int cancel_spatial_floor(float value){
 uint32_t u=cancel_spatial_bits(value),magnitude=u&UINT32_C(0x7fffffff);
 if(!magnitude)return 0;
 int exponent=(int)(magnitude>>23)-127;
 if(exponent<0)return u>>31?-1:0;
 unsigned shift=23u-(unsigned)exponent,significand=(magnitude&UINT32_C(0x7fffff))|UINT32_C(0x800000);
 int whole=(int)(significand>>shift);
 return u>>31?-whole-!!(significand&((UINT32_C(1)<<shift)-1u)):whole;
}
static int cancel_spatial_radius(float value){
 uint32_t u=cancel_spatial_bits(value);unsigned shift=23u-((u>>23)-127u);
 uint32_t significand=(u&UINT32_C(0x7fffff))|UINT32_C(0x800000);
 return (int)(significand>>shift)+!!(significand&((UINT32_C(1)<<shift)-1u))+2;
}
static void cancel_spatial_prepare(const RcaCancelPool*pool){
 cancel_spatial_ready=0;
 if(cancel_view_count<4||cancel_view_invalid)return;
 for(unsigned n=0;n<cancel_view_count;n++){
  const RcaCancel*r=&pool->region[cancel_view_index[n]];uint32_t radius=cancel_spatial_bits(r->radius);
  if(!cancel_spatial_coord(r->center.x)||!cancel_spatial_coord(r->center.y)||
     radius<UINT32_C(0x3f800000)||radius>UINT32_C(0x45800000))return;
 }
 for(unsigned cell=0;cell<42;cell++)cancel_spatial_cells[cell].count=0;
 for(unsigned n=0;n<cancel_view_count;n++){
  unsigned i=cancel_view_index[n];const RcaCancel*r=&pool->region[i];
  int x=cancel_spatial_floor(r->center.x),y=cancel_spatial_floor(r->center.y),radius=cancel_spatial_radius(r->radius);
  for(unsigned cy=0;cy<7;cy++)for(unsigned cx=0;cx<6;cx++)
   if((int)(cx*64)<=x+radius&&(int)((cx+1)*64)>=x-radius&&
      (int)(cy*64)<=y+radius&&(int)((cy+1)*64)>=y-radius)
   {
    CancelSpatialCell*cell=&cancel_spatial_cells[cy*6+cx];
    cell->index[cell->count++]=(uint8_t)i;
   }
 }
 cancel_spatial_ready=1;
}
static const CancelSpatialCell*cancel_spatial_query(RcaVec position){
 if(!cancel_spatial_ready||!cancel_spatial_coord(position.x)||!cancel_spatial_coord(position.y))return NULL;
 int x=cancel_spatial_floor(position.x),y=cancel_spatial_floor(position.y);
 if(x<0||x>=384||y<0||y>=448)return NULL;
#if defined(__riscv)
 unsigned flags;__asm__ volatile("frflags %0":"=r"(flags)::"memory");
 if(!(flags&1u))return NULL;
#else
 if(!fetestexcept(FE_INEXACT))return NULL;
#endif
 return &cancel_spatial_cells[(unsigned)(y/64)*6+(unsigned)(x/64)];
}

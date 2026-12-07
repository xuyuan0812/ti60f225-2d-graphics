/* Opt-in native paired evaluation, qualified against the actual scalar libm.
 * No memoization, angle quantization, or trajectory arithmetic changes. */
#include <errno.h>
volatile uint32_t ri_sincos_stage,ri_sincos_result,ri_sincos_fail_arg;
volatile uint32_t ri_sincos_expected_s,ri_sincos_expected_c,ri_sincos_actual_s,ri_sincos_actual_c;
volatile uint64_t ri_sincos_scalar_ticks,ri_sincos_pair_ticks;
static int ri_sincos_enabled;
#ifdef __riscv
extern void sincosf(float,float*,float*);
extern uint64_t demo9_ticks(void);
static inline unsigned ri_pair_csr(void){unsigned value;__asm__ volatile("frcsr %0":"=r"(value)::"memory");return value;}
static inline void ri_pair_set_csr(unsigned value){__asm__ volatile("fscsr %0"::"r"(value):"memory");}
#endif
void campaign_sincos_pair(float angle,float *cosine,float *sine)
{
#ifdef __riscv
 union{float f;uint32_t u;} bits={.f=angle};unsigned magnitude=bits.u&UINT32_C(0x7fffffff);
 if(ri_sincos_enabled&&magnitude>=UINT32_C(0x39800000)&&magnitude<=UINT32_C(0x40490fdb)&&!(ri_pair_csr()&224u)){
  sincosf(angle,sine,cosine);return;
 }
#endif
 *cosine=cosf(angle);*sine=sinf(angle);
}
int ri_sincos_qualify(void)
{
 ri_sincos_stage=1;ri_sincos_enabled=0;
#ifdef __riscv
 float (*volatile scalar_cos)(float)=cosf,(*volatile scalar_sin)(float)=sinf;
 unsigned saved=ri_pair_csr(),random=UINT32_C(0x391f417);int saved_errno=errno;
 ri_sincos_stage=2;
 for(unsigned n=0;n<131072;n++){
  random=random*UINT32_C(1664525)+UINT32_C(1013904223);
  uint32_t bits=UINT32_C(0x39800000)+random%(UINT32_C(0x40490fdb)-UINT32_C(0x39800000)+1u);
  if(n<128)bits=UINT32_C(0x3fc90fdb)-64u+n;
  if(random&1u)bits|=UINT32_C(0x80000000);
  union{float f;uint32_t u;} angle={.u=bits},sc,ss,pc,ps;
  unsigned seed=n&31u;errno=73;ri_pair_set_csr(seed);
  sc.f=scalar_cos(angle.f);ss.f=scalar_sin(angle.f);
  unsigned expected_csr=ri_pair_csr();int expected_errno=errno;
  errno=73;ri_pair_set_csr(seed);sincosf(angle.f,&ps.f,&pc.f);
  unsigned actual_csr=ri_pair_csr();
  if(sc.u!=pc.u||ss.u!=ps.u||expected_csr!=actual_csr||errno!=expected_errno){
   ri_sincos_fail_arg=bits;ri_sincos_expected_s=ss.u;ri_sincos_expected_c=sc.u;
   ri_sincos_actual_s=ps.u;ri_sincos_actual_c=pc.u;
   ri_pair_set_csr(saved);errno=saved_errno;ri_sincos_result=2;ri_sincos_stage=4;return 1;
  }
 }
 /* Qualification costs are not frame-rate measurements. */
 ri_sincos_stage=3;uint32_t sum=0;uint64_t start=demo9_ticks();
 for(unsigned n=0;n<8192;n++){
  float angle=(float)n*(6.2831853071795864769f/8192.f)-3.1415927410125732f;
  union{float f;uint32_t u;} c={.f=scalar_cos(angle)},s={.f=scalar_sin(angle)};sum^=c.u^s.u;
 }
 ri_sincos_scalar_ticks=demo9_ticks()-start;start=demo9_ticks();
 for(unsigned n=0;n<8192;n++){
  float angle=(float)n*(6.2831853071795864769f/8192.f)-3.1415927410125732f;
  union{float f;uint32_t u;} c,s;sincosf(angle,&s.f,&c.f);sum^=c.u^s.u;
 }
 ri_sincos_pair_ticks=demo9_ticks()-start;ri_sincos_actual_s=sum;
 ri_pair_set_csr(saved);errno=saved_errno;
 ri_sincos_enabled=ri_sincos_pair_ticks<ri_sincos_scalar_ticks;
 ri_sincos_result=ri_sincos_enabled?1u:3u;
#else
 ri_sincos_result=0;
#endif
 ri_sincos_stage=4;return 1;
}

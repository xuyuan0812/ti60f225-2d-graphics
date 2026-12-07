#include "title_clint_clock.h"
#include "soc.h"
#if !defined(__riscv) || !defined(__riscv_xlen) || __riscv_xlen != 32
#error "RV32-only direct CLINT adapter; never execute host MMIO"
#endif
_Static_assert(SYSTEM_CLINT_CTRL==0xf8b00000u,"unexpected CLINT mapping");
_Static_assert(SYSTEM_CLINT_HZ==100000000u,"unexpected CLINT rate");
#define REG32(a) (*(volatile uint32_t *)(uintptr_t)(a))
int title_clint_clock(void *ctx,uint64_t *now)
{
 if(ctx||!now)return 0;
 for(unsigned attempt=0;attempt<3;attempt++){
  __asm__ volatile("fence iorw, iorw" ::: "memory");
  uint32_t hi=REG32(SYSTEM_CLINT_CTRL+0xbffcu);
  uint32_t lo=REG32(SYSTEM_CLINT_CTRL+0xbff8u);
  uint32_t again=REG32(SYSTEM_CLINT_CTRL+0xbffcu);
  __asm__ volatile("fence iorw, iorw" ::: "memory");
  if(hi==again){*now=((uint64_t)hi<<32)|lo;return 1;}
 }
 return 0;
}

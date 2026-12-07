volatile uint32_t app_fpclass_selftest_stage,app_fpclass_selftest_result;
volatile uint32_t app_sprite_round_selftest_result;
#if defined(__riscv_flen) && __riscv_flen >= 64
#include "../unit11/src/target_sprite_round.h"
static int sprite_round_selftest(void)
{
    static const unsigned pivots[]={0,1,7,8,16,64};
    unsigned prior,case_index=0;
    __asm__ volatile("csrr %0,fcsr":"=r"(prior));
    for(unsigned mode=0;mode<5;mode++){
        __asm__ volatile("csrw frm,%0"::"r"(mode):"memory");
        for(int half=-128;half<=1024;half++)for(int side=-1;side<=1;side++){
            union {float f;uint32_t u;} center={.f=(float)half*.5f};
            if(side&&center.f==0)center.u=side<0?0x80000001u:1u;
            else if(side)center.u+=(center.f<0?-side:side);
            if(center.f< -64.f||center.f>512.f)continue;
            for(unsigned i=0;i<sizeof pivots/sizeof pivots[0];i++){
                ++case_index;
                if(target_sprite_round_shift(center.f,pivots[i])!=
                   target_sprite_round_shift_generic(center.f,pivots[i])){
                    app_sprite_round_selftest_result=case_index+1;
                    __asm__ volatile("csrw fcsr,%0"::"r"(prior):"memory");return 0;
                }
            }
        }
    }
    __asm__ volatile("csrw fcsr,%0"::"r"(prior):"memory");
    app_sprite_round_selftest_result=1;return 1;
}
static int fpclass_selftest(void)
{
    static const uint32_t singles[]={0,0x80000000,1,0x80000001,0x7fffff,0x800000,0x7f7fffff,0x7f800000,0xff800000,0x7f800001,0xff800001,0x7fc00000,0xffffffff};
    static const uint64_t doubles[]={0,UINT64_C(0x8000000000000000),1,UINT64_C(0x8000000000000001),UINT64_C(0xfffffffffffff),UINT64_C(0x10000000000000),UINT64_C(0x7fefffffffffffff),UINT64_C(0x7ff0000000000000),UINT64_C(0xfff0000000000000),UINT64_C(0x7ff0000000000001),UINT64_C(0xfff0000000000001),UINT64_C(0x7ff8000000000000),UINT64_MAX};
    uint32_t prior,flags,rng=0x3948872;app_fpclass_selftest_stage=1;
    __asm__ volatile("csrr %0,fcsr\nli t0,0x1b\ncsrw fcsr,t0":"=r"(prior)::"t0","memory");
    for(unsigned i=0;i<65536;i++){
        rng=rng*1664525u+1013904223u;uint32_t bits=i<13?singles[i]:rng;float f;memcpy(&f,&bits,4);
        int expected=(bits&UINT32_C(0x7f800000))!=UINT32_C(0x7f800000);
        if(target_finite_f(f)!=expected){app_fpclass_selftest_result=2*i+2;return 0;}
        uint32_t tuple[4]={bits,singles[i%13],singles[(i/13)%13],rng};float values[4];
        memcpy(values,tuple,sizeof values);int pair=1,quad=1;
        for(unsigned j=0;j<4;j++){
            int finite=(tuple[j]&UINT32_C(0x7f800000))!=UINT32_C(0x7f800000);
            if(j<2)pair&=finite;
            quad&=finite;
        }
        if(target_finite_2f(values[0],values[1])!=pair||
           target_finite_4f(values[0],values[1],values[2],values[3])!=quad){
            app_fpclass_selftest_result=UINT32_C(0x40000000)+i;return 0;
        }
        rng=rng*1664525u+1013904223u;uint64_t dbits=i<13?doubles[i]:((uint64_t)bits<<32)|rng;double d;memcpy(&d,&dbits,8);
        expected=(dbits&UINT64_C(0x7ff0000000000000))!=UINT64_C(0x7ff0000000000000);
        if(target_finite_d(d)!=expected){app_fpclass_selftest_result=2*i+3;return 0;}
    }
    __asm__ volatile("csrr %0,fcsr\ncsrw fcsr,%1":"=&r"(flags):"r"(prior):"memory");
    if(flags!=0x1b){app_fpclass_selftest_result=1;return 0;}
    if(!sprite_round_selftest())return 0;
    app_fpclass_selftest_stage=2;app_fpclass_selftest_result=1;return 1;
}
#else
static int fpclass_selftest(void){return 1;}
#endif

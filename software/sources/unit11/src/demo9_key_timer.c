/* BSP CLINT register layout and RV32 compare-write order; no PLIC or GPIO IRQ. */
#include "demo9_key_timer.h"
#include "demo9_display.h"
#include "soc.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define SAMPLE_TICKS UINT64_C(100000)
_Static_assert(SYSTEM_CLINT_HZ == 100000000, "Recheck debounce and sampling times");
_Static_assert(SYSTEM_GPIO_0_IO_CTRL == 0xf8015000, "Recheck V4 GPIO mapping");

static demo9_keys_t *input;

static void compare(uint64_t when)
{
    /* Same high=max, low, high sequence as this project's clint_setCmp(). */
    REG(SYSTEM_CLINT_CTRL + 0x4004u) = UINT32_MAX;
    REG(SYSTEM_CLINT_CTRL + 0x4000u) = (uint32_t)when;
    REG(SYSTEM_CLINT_CTRL + 0x4004u) = (uint32_t)(when >> 32);
    demo9_to_device();
}

void demo9_key_timer_start(demo9_keys_t *keys)
{
    uint64_t now = demo9_ticks();
    input = keys;
    demo9_keys_init(keys, REG(SYSTEM_GPIO_0_IO_CTRL), now);
    compare(now + SAMPLE_TICKS);
    __asm__ volatile("csrw mie, %0\ncsrsi mstatus, 8" :: "r"(128u) : "memory");
}

void demo9_key_timer_interrupt(void)
{
    uint64_t now = demo9_ticks();
    /* A delayed ISR samples once; it never invents samples for missed periods. */
    compare(now + SAMPLE_TICKS);
    demo9_keys_sample(input, REG(SYSTEM_GPIO_0_IO_CTRL), now);
}

void demo9_key_timer_stop(void)
{
    __asm__ volatile("csrwi mie, 0\ncsrci mstatus, 8" ::: "memory");
    compare(UINT64_MAX);
}

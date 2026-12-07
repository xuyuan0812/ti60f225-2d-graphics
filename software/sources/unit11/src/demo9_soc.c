#include "demo9_display.h"
#include "soc.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
_Static_assert(SYSTEM_CLINT_HZ == 100000000, "Recheck platform timeouts");

uint64_t demo9_ticks(void)
{
    /* BSP clint_getTime's high/low/high algorithm, without unused BSP helpers. */
    uint32_t high, low;
    do {
        high = REG(SYSTEM_CLINT_CTRL + 0xbffcu);
        low = REG(SYSTEM_CLINT_CTRL + 0xbff8u);
    } while (REG(SYSTEM_CLINT_CTRL + 0xbffcu) != high);
    return ((uint64_t)high << 32) | low;
}
bool demo9_ddr_ready(void) { return (REG(0xf8100204u) & 1u) != 0; }
void demo9_to_device(void)
{ __asm__ volatile("fence iorw, iorw" ::: "memory"); }
void demo9_from_device(void)
{
    /* Same BSP instruction and ordering as the completed stage-1 CPU tests. */
    __asm__ volatile("fence iorw, iorw\n.word 0x0000500f\nfence iorw, iorw"
                     ::: "memory");
}

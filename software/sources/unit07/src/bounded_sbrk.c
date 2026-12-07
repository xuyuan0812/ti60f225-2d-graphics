/* Single-hart allocator for foreground code.
 * The GMI1 loader and linker script define the application memory layout.
 * __heap_start and __heap_end bound each allocation.
 * Link this _sbrk implementation ahead of libc/libnosys.
 */
#include "target_memory_budget.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
extern unsigned char __heap_start[], __heap_end[];
extern unsigned char __target_memory_contract_version[], __game_allocation_budget[];
extern unsigned char __stack_bottom[], __stack_top[], _end[], _edata[], __bss_start[];
extern unsigned char __required_boot_image_format[], __required_boot_image_version[];
static uintptr_t current_break;

int target_game_memory_ready(void)
{
    return (uintptr_t)__target_memory_contract_version == 2u &&
           (uintptr_t)__game_allocation_budget == UI_GAME_ALLOCATION_BUDGET &&
           (uintptr_t)__required_boot_image_format == UINT32_C(0x31494d47) &&
           (uintptr_t)__required_boot_image_version == 1u &&
           (uintptr_t)__bss_start >= (uintptr_t)_edata &&
           (uintptr_t)__bss_start <= (uintptr_t)_end &&
           (((uintptr_t)__bss_start | (uintptr_t)_end | (uintptr_t)_edata) & 3u) == 0 &&
           (uintptr_t)__heap_start == UINT32_C(0x04000000) &&
           (uintptr_t)__heap_end == UINT32_C(0x08000000) &&
           (uintptr_t)__stack_bottom == UINT32_C(0x003f0000) &&
           (uintptr_t)__stack_top == UINT32_C(0x00400000) &&
           (uintptr_t)_edata >= UINT32_C(0x1000) &&
           (uintptr_t)_edata <= (uintptr_t)_end &&
           (uintptr_t)_end <= UINT32_C(0x3f0000);
}

void *_sbrk(ptrdiff_t increment)
{
    uintptr_t base = (uintptr_t)__heap_start;
    uintptr_t limit = (uintptr_t)__heap_end;
    uintptr_t old;
    /* Deliberately refuse shrink/trim. free still reuses allocator free chunks.
     * Never negate increment: PTRDIFF_MIN must also fail without overflow.
     * Do not round increments: sbrk is byte-exact, malloc manages alignment.
     */
    if (!target_game_memory_ready() || increment < 0) {
        errno = ENOMEM;
        return (void *)-1;
    }
    old = current_break ? current_break : base;
    if (old < base || old > limit || (uintptr_t)increment > limit - old) {
        errno = ENOMEM;
        return (void *)-1;
    }
    current_break = old + (uintptr_t)increment;
    return (void *)old;
}

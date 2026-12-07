#ifndef TITLE_CLINT_CLOCK_H
#define TITLE_CLINT_CLOCK_H
#include <stdint.h>
/* RV32 direct CLINT high/low/high sampler. At most3 consistency attempts, each
 *3 volatile reads. Finite loop count is NOT bounded MMIO response, trap fixup,
 * physical isolation or a cancellation guarantee. Return0 preserves *now.
 * ctx must be NULL; sole foreground caller; nonalias/live output. */
int title_clint_clock(void *ctx,uint64_t *now);
#endif

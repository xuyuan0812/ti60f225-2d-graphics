#ifndef TARGET_MEMORY_BUDGET_V2_H
#define TARGET_MEMORY_BUDGET_V2_H
/* Explicit new CPU-memory contract v2; force-include for target/game builds.
 * Not a declaration of physically qualified RAM or contiguous free capacity.
 */
#ifdef UI_GAME_ALLOCATION_BUDGET
#if UI_GAME_ALLOCATION_BUDGET != 67108864u
#error "Memory v2 requires the paired 64 MiB stage-admission budget"
#endif
#else
#define UI_GAME_ALLOCATION_BUDGET 67108864u
#endif
#define TARGET_MEMORY_CONTRACT_VERSION 2u
#endif

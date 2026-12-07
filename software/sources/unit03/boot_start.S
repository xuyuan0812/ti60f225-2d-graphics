    .section .init
    .globl _boot_start
    .type _boot_start,@function
_boot_start:
    csrwi mie, 0
    csrci mstatus, 8
    .option push
    .option norelax
    la gp, __global_pointer$
    .option pop
    la sp, _sp
    la t0, boot_fault
    csrw mtvec, t0
    la t0, __bss_start
    la t1, _end
1:
    bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:
    call boot_main
    .balign 4
    .globl boot_fault
boot_fault:
    csrr t0, mcause
    la t1, boot_mcause
    sw t0, 0(t1)
    csrr t0, mepc
    la t1, boot_mepc
    sw t0, 0(t1)
    csrr t0, mtval
    la t1, boot_mtval
    sw t0, 0(t1)
3:
    j 3b

/* RV32IM leaf function. Fault fixup resumes at the named failure label,
 * never by guessing instruction length. Existing trap.S preserves t0/a0/a1.
 * Caller masks MIE: trap.S does not preserve outer mepc for nested traps. */
.section .text.controller_try_load,"ax",@progbits
.option push
.option norvc
.balign 4
.global controller_try_load
.type controller_try_load,@function
controller_try_load:
.global controller_load_instruction
controller_load_instruction:
    lw t0, 0(a0)
    sw t0, 0(a1)
    li a0, 1
    ret
.global controller_load_failed
controller_load_failed:
    li a0, 0
    ret
.size controller_try_load, .-controller_try_load
.option pop

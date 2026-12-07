OUTPUT_ARCH("riscv")
ENTRY(_boot_start)
MEMORY { boot (rwx) : ORIGIN = 0xf9000000, LENGTH = 4K }
PHDRS { boot PT_LOAD; }
SECTIONS
{
    .init : { KEEP(*(.init)) } >boot :boot
    .text : { *(.text .text.*) } >boot :boot
    .data : ALIGN(4)
    {
        *(.rodata .rodata.* .srodata .srodata.*)
        *(.data .data.*)
        __global_pointer$ = . + 0x7f0;
        *(.sdata .sdata.*)
        . = ALIGN(4);
    } >boot :boot
    .bss (NOLOAD) : ALIGN(4)
    {
        __bss_start = .;
        *(.sbss .sbss.* .bss .bss.* COMMON)
        . = ALIGN(4);
        _end = .;
    } >boot :boot
    ASSERT(_end <= ORIGIN(boot) + LENGTH(boot) - 1024,
           "Boot code/data overlap the reserved 1KiB stack")
    .stack (ORIGIN(boot) + LENGTH(boot) - 1024) (NOLOAD) :
    {
        _boot_stack_bottom = .;
        . += 1024;
        _sp = .;
    } >boot :boot
    /DISCARD/ : { *(.eh_frame .eh_frame.*) }
}

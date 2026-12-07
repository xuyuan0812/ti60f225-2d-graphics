OUTPUT_ARCH( "riscv" )

ENTRY( _start )

MEMORY
{
  ram  (wxai!r) : ORIGIN = 0x00001000, LENGTH = 0x003ef000
  stack (rw) : ORIGIN = 0x003f0000, LENGTH = 64K
}

PHDRS
{
  ram PT_LOAD;
}

SECTIONS
{
  /* WIP policy reservations, not board-qualified RAM. */
  __heap_start = 0x04000000;
  __heap_end = 0x08000000;
  __target_memory_contract_version = 2;
  __game_allocation_budget = 0x04000000;
  _heap_end = __heap_end;
  __stack_bottom = ORIGIN(stack);
  __stack_top = ORIGIN(stack) + LENGTH(stack);
  __stack_size = LENGTH(stack);
  /* MUST pair with GMI1/version1 header loader, NEVER old fixed-copy boot. */
  __required_boot_image_format = 0x31494d47;
  __required_boot_image_version = 1;
  __image_region_end = 0x003f0000;

  .init           :
  {
    KEEP (*(SORT_NONE(.init)))
  } >ram AT>ram :ram

  .text           :
  {
    *(.text.Proc_1);
    *(.text.Proc_2);
    *(.text.Proc_3);
    *(.text.Proc_4);
    *(.text.Proc_5);
    *(.text.Proc_6);
    *(.text.Proc_7);
    *(.text.Proc_8);
    *(.text.Func_1);
    *(.text.Func_2);
    *(.text.Func_3);
    *(.text.strcpy);
    *libc.a:*(.text .text.*)
    *(.text.main);
    *(.text.unlikely .text.unlikely.*)
    *(.text.startup .text.startup.*)
    *(.text .text.*)
    *(.gnu.linkonce.t.*)
    *(.note.gnu.build-id)
  } >ram AT>ram :ram

  .fini           :
  {
    KEEP (*(SORT_NONE(.fini)))
  } >ram AT>ram :ram

  PROVIDE (__etext = .);
  PROVIDE (_etext = .);
  PROVIDE (etext = .);

  . = ALIGN(4);

  .preinit_array  :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >ram AT>ram :ram

  .init_array     :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
    KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >ram AT>ram :ram

  .fini_array     :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
    KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >ram AT>ram :ram

  .ctors          :
  {
    /* gcc uses crtbegin.o to find the start of
       the constructors, so we make sure it is
       first.  Because this is a wildcard, it
       doesn't matter if the user does not
       actually link against crtbegin.o; the
       linker won't look for a file to match a
       wildcard.  The wildcard also means that it
       doesn't matter which directory crtbegin.o
       is in.  */
    KEEP (*crtbegin.o(.ctors))
    KEEP (*crtbegin?.o(.ctors))
    /* We don't want to include the .ctor section from
       the crtend.o file until after the sorted ctors.
       The .ctor section from the crtend file contains the
       end of ctors marker and it must be last */
    KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
    KEEP (*(SORT(.ctors.*)))
    KEEP (*(.ctors))
  } >ram AT>ram :ram

  .dtors          :
  {
    KEEP (*crtbegin.o(.dtors))
    KEEP (*crtbegin?.o(.dtors))
    KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
    KEEP (*(SORT(.dtors.*)))
    KEEP (*(.dtors))
  } >ram AT>ram :ram

  .lalign         : ALIGN(4)
  {
    PROVIDE( _data_lma = . );
  } >ram AT>ram :ram

  .dalign         : ALIGN(4)
  {
    PROVIDE( _data = . );
  } >ram AT>ram :ram

  .data          :
  {
    *(.rdata)
    *(.rodata .rodata.*)
    *(.gnu.linkonce.r.*)
    *(.data .data.*)
    *(.gnu.linkonce.d.*)
    . = ALIGN(8);
    PROVIDE( __global_pointer$ = . + 0x7F0 );
    *(.sdata .sdata.*)
    *(.gnu.linkonce.s.*)
    . = ALIGN(8);
    *(.srodata.cst16)
    *(.srodata.cst8)
    *(.srodata.cst4)
    *(.srodata.cst2)
    *(.srodata .srodata.*)
    . += 10; /* fix for linker false error message */
    . = ALIGN(4); /* Header payload length is four-byte aligned. */
  } >ram AT>ram :ram

  . = ALIGN(4);
  PROVIDE( _edata = . );
  PROVIDE( edata = . );

  PROVIDE( _fbss = . );
  PROVIDE( __bss_start = . );
  .bss            :
  {
    *(.sbss*)
    *(.gnu.linkonce.sb.*)
    *(.bss .bss.*)
    *(.gnu.linkonce.b.*)
    *(COMMON)
    . = ALIGN(4);
  } >ram AT>ram :ram

  . = ALIGN(8);
  PROVIDE( _end = . );
  PROVIDE( end = . );

  /* No file bytes or PT_LOAD expansion for the remote stack. Startup uses _sp. */
  .stack ORIGIN(stack) (NOLOAD) :
  {
    . += LENGTH(stack);
    _sp = .;
    __freertos_irq_stack_top = .;
  } >stack :NONE

  __image_load_end = _edata;
  __image_memory_end = _end;
  ASSERT(__bss_start >= _edata, "BSS clear overlaps initialized image")
  ASSERT(_end >= __bss_start, "Invalid BSS clear interval")
  ASSERT(((__bss_start | _end | _edata) & 3) == 0, "Startup word-copy/zero alignment")
  ASSERT(_edata <= __image_region_end, "Loaded App exceeds GMI1 DDR payload bound")
  ASSERT(_end <= __image_region_end, "Static App/BSS overlaps dedicated stack")
  ASSERT(__stack_bottom >= __image_region_end, "Stack overlaps App")
  ASSERT(__stack_top == 0x00400000, "Stack boundary changed")
  ASSERT(__heap_start >= 0x03000000, "Heap overlaps graphics/probe reservation")
  ASSERT(__heap_start >= __stack_top, "Heap overlaps stack")
  ASSERT(__game_allocation_budget == __heap_end - __heap_start, "Budget/arena mismatch")
  ASSERT((__stack_top & 15) == 0, "RV32 ABI stack alignment")
  ASSERT((__heap_start & 15) == 0, "Heap base alignment")
  ASSERT(__heap_start < __heap_end, "Empty/reversed heap")
  ASSERT(__heap_end <= 0x10000000, "Heap exceeds configured 28-bit DDR aperture")
}

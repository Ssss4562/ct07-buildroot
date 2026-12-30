ENTRY(vm_main)
PHDRS { code PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
  . = 0x1000;
  .text : { *(.text*) *(.rodata*) } :code
  . = ALIGN(0x1000);
  .data : { *(.data*) *(.bss*) *(COMMON) } :data
  /DISCARD/ : { *(.comment*) *(.ARM.exidx*) *(.ARM.extab*) }
}

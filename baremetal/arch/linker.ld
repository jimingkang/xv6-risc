ENTRY(_start)
MEMORY {
  iram (rx) : ORIGIN = 0x40080000, LENGTH = 0x20000
  dram (rw) : ORIGIN = 0x3ffb0000, LENGTH = 0x2c000
  stacks (rw) : ORIGIN = 0x3ffe8000, LENGTH = 0x18000
  irom (rx) : ORIGIN = 0x400d0020, LENGTH = 0x0fffe0
  drom (r) : ORIGIN = 0x3f400020, LENGTH = 0x0fffe0
}
SECTIONS {
  .flash.rodata : ALIGN(4) {
    KEEP(*(.rodata.app_desc))
    *(.rodata .rodata.* .srodata .srodata.*)
  } > drom
  .flash.text : ALIGN(4) { KEEP(*(.flash.text)) } > irom
  .vectors : ALIGN(1024) { KEEP(*(.vectors)) } > iram
  .text : ALIGN(4) {
    *(.literal .literal.*)
    *(.text.startup)
    *(.text .text.*)
  } > iram
  .data : ALIGN(4) { *(.data .data.* .sdata .sdata.*) } > dram
  .bss (NOLOAD) : ALIGN(16) {
    _bss_start = .;
    *(.bss .bss.* .sbss .sbss.* COMMON)
    . = ALIGN(16);
    _bss_end = .;
  } > dram
  .stacks (NOLOAD) : ALIGN(16) {
    *(.stacks)
    . = ALIGN(16);
    . += 4096;
    _boot_stack_top = .;
  } > stacks
  /DISCARD/ : { *(.comment .note* .eh_frame* .xt.* .debug*) }
}
ASSERT(SIZEOF(.flash.rodata) < 0x100000, "DROM exceeds application partition")

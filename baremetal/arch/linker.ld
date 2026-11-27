ENTRY(_start)
MEMORY {
  iram (rx) : ORIGIN = 0x40080000, LENGTH = 0x10000
  dram (rw) : ORIGIN = 0x3ffb0000, LENGTH = 0x2c000
  stacks (rw) : ORIGIN = 0x3ffe8000, LENGTH = 0x11000
  irom (rx) : ORIGIN = 0x400d0020, LENGTH = 0x0fffe0
  usercode (rx) : ORIGIN = 0x40090000, LENGTH = 0x4000
  textscratch (rw) : ORIGIN = 0x40094000, LENGTH = 0x4000
  textstore (rw) : ORIGIN = 0x40098000, LENGTH = 0x8000
  execscratch (rw) : ORIGIN = 0x3fff9000, LENGTH = 0x2000
  irqstack (rw) : ORIGIN = 0x3fffb000, LENGTH = 0x1000
  userram (rw) : ORIGIN = 0x3fffc000, LENGTH = 0x4000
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
  .user_text_scratch (NOLOAD) : { *(.user_text_scratch) } > textscratch
  .user_text_store (NOLOAD) : { *(.user_text_store) } > textstore
  .exec_scratch (NOLOAD) : { *(.exec_scratch) } > execscratch
  .user_code (NOLOAD) : { . += 0x4000; } > usercode
  .irq_stack (NOLOAD) : { . += 0x1000 - 16; _irq_stack_top = .; } > irqstack
  .user_ram (NOLOAD) : { . += 0x4000; } > userram
  /DISCARD/ : { *(.comment .note* .eh_frame* .xt.* .debug*) }
}
ASSERT(SIZEOF(.flash.rodata) < 0x100000, "DROM exceeds application partition")

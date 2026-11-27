ENTRY(_user_start)
PHDRS {
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    abi PT_NOTE FLAGS(4);
}
SECTIONS {
    .text 0x40090000 : ALIGN(4) {
        *(.literal .literal.*)
        *(.text.startup)
        *(.text .text.*)
    } :text
    .data 0x3fffc000 : ALIGN(4) {
        *(.rodata .rodata.* .srodata .srodata.*)
        *(.data .data.* .sdata .sdata.*)
    } :data
    .bss (NOLOAD) : ALIGN(4) { *(.bss .bss.* .sbss .sbss.* COMMON) } :data
    .note.xv6 0 : { KEEP(*(.note.xv6)) } :abi
    /DISCARD/ : { *(.comment .note.GNU-stack .eh_frame* .xt.* .debug*) }
}
ASSERT(SIZEOF(.text) <= 0x4000, "user text too large")
ASSERT(SIZEOF(.data) + SIZEOF(.bss) <= 0x2000, "user data too large")

    .section .text.startup,"ax"
    .align 4
    .global _start
    .type _start,@function
_start:
    rsil a2, 15
    movi a2, 0
    wsr a2, INTENABLE
    wsr a2, WINDOWBASE
    movi a2, 1
    wsr a2, WINDOWSTART
    movi a2, 15
    wsr a2, PS
    rsync
    movi a1, _boot_stack_top
    movi a2, _bss_start
    movi a3, _bss_end
    movi a4, 0
1:
    bgeu a2, a3, 2f
    s32i a4, a2, 0
    addi a2, a2, 4
    j 1b
2:
    movi a2, xv6_vectors
    wsr a2, VECBASE
    isync
    call0 xv6_kernel_main
3:
    j 3b

// The retained IDF bootloader unconditionally configures both DROM and IROM.
// Provide a real (unused) IROM mapping; all scheduler/kernel code stays in IRAM.
    .section .flash.text,"ax"
    .global xv6_flash_anchor
xv6_flash_anchor:
    nop
    ret
    .balign 4

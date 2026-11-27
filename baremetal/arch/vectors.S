    .section .vectors,"ax"
    .balign 1024
    .global xv6_vectors
xv6_vectors:
    j xv6_fatal_vector
    .org 0x40
    j xv6_fatal_vector
    .org 0x80
    j xv6_fatal_vector
    .org 0xc0
    j xv6_fatal_vector
    .org 0x100
    j xv6_fatal_vector
    .org 0x140
    j xv6_fatal_vector
    .org 0x180
    j xv6_fatal_vector
    .org 0x1c0
    j xv6_irq_entry
    .org 0x200
    j xv6_fatal_vector
    .org 0x240
    j xv6_fatal_vector
    .org 0x280
    j xv6_fatal_vector
    .org 0x2c0
    j xv6_fatal_vector
    .org 0x300
    j xv6_fatal_vector
    .org 0x340
    j xv6_user_exception_entry
    .org 0x3c0
    j xv6_fatal_vector
    .org 0x400

    .section .text.irq,"ax"
    .align 4
xv6_irq_entry:
    wsr a0, EXCSAVE3
    addi a1, a1, -96
    s32i a2, a1, 8
    s32i a3, a1, 12
    s32i a4, a1, 16
    s32i a5, a1, 20
    s32i a6, a1, 24
    s32i a7, a1, 28
    s32i a8, a1, 32
    s32i a9, a1, 36
    s32i a10, a1, 40
    s32i a11, a1, 44
    s32i a12, a1, 48
    s32i a13, a1, 52
    s32i a14, a1, 56
    s32i a15, a1, 60
    rsr a2, EXCSAVE3
    s32i a2, a1, 0
    addi a2, a1, 96
    s32i a2, a1, 4
    rsr a2, EPC3
    s32i a2, a1, 64
    rsr a2, EPS3
    s32i a2, a1, 68
    rsr a2, SAR
    s32i a2, a1, 72
    rsr a2, LBEG
    s32i a2, a1, 76
    rsr a2, LEND
    s32i a2, a1, 80
    rsr a2, LCOUNT
    s32i a2, a1, 84
    rur a2, THREADPTR
    s32i a2, a1, 88
    mov a2, a1
    movi a1, _irq_stack_top
    call0 xv6_irq_dispatch
    j xv6_frame_restore

    .global xv6_context_start
    .type xv6_context_start,@function
xv6_context_start:
xv6_frame_restore:
    mov a1, a2
    l32i a0, a1, 64
    wsr a0, EPC3
    l32i a0, a1, 68
    wsr a0, EPS3
    l32i a0, a1, 72
    wsr a0, SAR
    l32i a0, a1, 76
    wsr a0, LBEG
    l32i a0, a1, 80
    wsr a0, LEND
    l32i a0, a1, 84
    wsr a0, LCOUNT
    l32i a0, a1, 88
    wur a0, THREADPTR
    l32i a2, a1, 8
    l32i a3, a1, 12
    l32i a4, a1, 16
    l32i a5, a1, 20
    l32i a6, a1, 24
    l32i a7, a1, 28
    l32i a8, a1, 32
    l32i a9, a1, 36
    l32i a10, a1, 40
    l32i a11, a1, 44
    l32i a12, a1, 48
    l32i a13, a1, 52
    l32i a14, a1, 56
    l32i a15, a1, 60
    l32i a0, a1, 0
    l32i a1, a1, 4
    rfi 3

xv6_fatal_vector:
    rsil a0, 15
    movi a1, _boot_stack_top
    rsr a2, EXCCAUSE
    rsr a3, EPC1
    rsr a4, EXCVADDR
    call0 xv6_exception
1:  j 1b

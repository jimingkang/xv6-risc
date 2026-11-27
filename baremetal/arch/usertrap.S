    .section .text.usertrap,"ax"
    .balign 4
    .global xv6_user_exception_entry
xv6_user_exception_entry:
    wsr a0, EXCSAVE1
    rsil a0, 15
    addi a1, a1, -96
    s32i a0, a1, 68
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
    rsr a2, EXCSAVE1
    s32i a2, a1, 0
    addi a2, a1, 96
    s32i a2, a1, 4
    rsr a2, EPC1
    s32i a2, a1, 64
    l32i a2, a1, 68
    movi a3, -17
    and a2, a2, a3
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
    rsr a3, EXCCAUSE
    movi a4, xv6_user_kernel_sp
    l32i a1, a4, 0
    // C handler copies the user frame before enabling timer preemption.
    movi a4, 15
    wsr a4, PS
    rsync
    call0 xv6_user_syscall
1:  j 1b

    .section .text.worker,"ax"
    .align 4
    .global xv6_busy_worker
    .type xv6_busy_worker,@function
// arg: volatile { uint32_t iterations, stop, errors; }
// Deliberately NEVER calls yield/sleep: it must be preempted by the timer.
xv6_busy_worker:
    addi a1, a1, -16
    s32i a12, a1, 0
    s32i a13, a1, 4
    s32i a14, a1, 8
    s32i a15, a1, 12
    movi a12, 0x12345678
    movi a13, 0x76543210
    movi a14, 0
1:
    l32i a3, a2, 4
    bnez a3, 3f
    movi a3, 0x12345678
    bne a12, a3, 2f
    movi a3, 0x76543210
    bne a13, a3, 2f
    l32i a3, a2, 0
    bne a14, a3, 2f
    addi a14, a14, 1
    s32i a14, a2, 0
    j 1b
2:
    l32i a3, a2, 8
    addi a3, a3, 1
    s32i a3, a2, 8
3:
    l32i a12, a1, 0
    l32i a13, a1, 4
    l32i a14, a1, 8
    l32i a15, a1, 12
    addi a1, a1, 16
    ret

    .section .text.startup,"ax"
    .balign 4
    .global _user_start
_user_start:
    call0 main
    mov a3, a2
    movi a2, 1
    syscall
1:  j 1b

    .section .text.usyscall,"ax"
    .global u_syscall
u_syscall:
    syscall
    ret

    .section .note.xv6,"",@note
    .balign 4
    .long 4, 8, 1
    .asciz "XV6"
    .long 1, 0

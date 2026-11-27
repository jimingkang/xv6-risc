#pragma once
#include "sched.h"
#include <stdint.h>

#define U_MAXPROC 2
#define U_BASE 0x3fffc000u
#define U_DATA_SIZE 8192u
#define U_MEM_SIZE 16384u
#define U_END (U_BASE + U_MEM_SIZE)
#define U_CODE 0x40090000u
#define U_CODE_SIZE 16384u
#define U_MAXARGS 8
#define U_ARG_BYTES 64

enum { SYS_EXIT = 1, SYS_WRITE, SYS_GETPID, SYS_SLEEP, SYS_FORK, SYS_EXEC,
       SYS_WAIT, SYS_OPEN, SYS_READ, SYS_CLOSE, SYS_GETPPID };

extern uintptr_t xv6_user_kernel_sp;
void xv6_user_init(void);
void xv6_user_switch(int old_task, int new_task);
int xv6_user_frame_allowed(int task, const xv6_frame *frame);
int xv6_user_task_reserved(int task);
void xv6_user_syscall(xv6_frame *frame, unsigned cause) __attribute__((noreturn));
int xv6_user_run(int argc, char **argv);
void xv6_user_dump(void);

typedef struct {
    unsigned char ident[16];
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} u_elf_header;
typedef struct { uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align; } u_elf_phdr;
typedef struct { u_elf_phdr code, data, note; uint32_t entry; } u_elf_layout;
int xv6_user_elf_check(const u_elf_header *, const u_elf_phdr *, uint32_t size, u_elf_layout *);
int xv6_user_abi_check(const uint32_t note[6]);

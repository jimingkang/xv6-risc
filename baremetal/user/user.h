#pragma once
#include <stdint.h>

enum { U_READ = 1, U_WRITE = 2, U_CREATE = 4, U_TRUNC = 8, U_APPEND = 16 };
int u_syscall(int number, uintptr_t a, uintptr_t b, uintptr_t c);
static inline int u_write(int fd, const void *p, unsigned n) { return u_syscall(2, fd, (uintptr_t)p, n); }
static inline int u_getpid(void) { return u_syscall(3, 0, 0, 0); }
static inline int u_sleep(unsigned ticks) { return u_syscall(4, ticks, 0, 0); }
static inline int u_fork(void) { return u_syscall(5, 0, 0, 0); }
static inline int u_exec(const char *p, char *const argv[]) { return u_syscall(6, (uintptr_t)p, (uintptr_t)argv, 0); }
static inline int u_wait(int *status) { return u_syscall(7, (uintptr_t)status, 0, 0); }
static inline int u_open(const char *p, unsigned flags) { return u_syscall(8, (uintptr_t)p, flags, 0); }
static inline int u_read(int fd, void *p, unsigned n) { return u_syscall(9, fd, (uintptr_t)p, n); }
static inline int u_close(int fd) { return u_syscall(10, fd, 0, 0); }
static inline int u_getppid(void) { return u_syscall(11, 0, 0, 0); }
static inline unsigned u_strlen(const char *p) { unsigned n=0; while(p[n])++n; return n; }
static inline int u_streq(const char *a,const char *b) { while(*a && *a==*b){++a;++b;} return *a==*b; }
static inline void u_puts(const char *p) { u_write(1,p,u_strlen(p)); }
static inline void u_number(int n) {
    char s[16]; unsigned at=sizeof(s), v=n<0?0u-(unsigned)n:(unsigned)n;
    do { s[--at]='0'+v%10;v/=10; }while(v);
    if(n<0) { s[--at]='-'; }
    u_write(1,s+at,sizeof(s)-at);
}

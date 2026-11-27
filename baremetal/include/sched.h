#pragma once
#include <stdint.h>
#include <stddef.h>

#define XV6_TICK_HZ 100u
#define XV6_CPU_HZ 80000000u /* retained bootloader is explicitly configured for 80 MHz */
#define XV6_NPROC 8
#define XV6_STACK_BYTES 8192
#define XV6_TIMER_IRQ (1u << 15)
#define XV6_YIELD_IRQ (1u << 29)

// Must match arch/vectors.S. No register-window or floating-point state in call0.
typedef struct {
    uint32_t a[16];
    uint32_t pc, ps, sar, lbeg, lend, lcount, threadptr, reserved;
} xv6_frame;
_Static_assert(sizeof(xv6_frame) == 96, "assembly frame size");

enum xv6_state { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };
typedef struct {
    xv6_frame *frame;
    enum xv6_state state;
    const char *name;
    void (*entry)(void *);
    void *arg;
    const void *channel;
    uint32_t deadline, switches, timer_runs;
    int timed;
} xv6_proc;

uint32_t xv6_irq_save(void);
void xv6_irq_restore(uint32_t ps);
int xv6_pid(void);
uint32_t xv6_ticks(void);
void xv6_yield(void);
void xv6_sleep(unsigned ticks);
void xv6_sleep_channel(const void *channel, uint32_t restore_ps);
void xv6_wakeup(const void *channel);
int xv6_spawn(const char *name, void (*entry)(void *), void *arg);
void xv6_exit(void) __attribute__((noreturn));
void xv6_sched_dump(void);
void xv6_trace_begin(void);
void xv6_trace_dump(void);
int xv6_proc_stats(int pid, xv6_proc *out);
uintptr_t xv6_task_stack_top(int pid);
void xv6_reap_task(int pid);
void xv6_sched_init(void);
void xv6_sched_start(void) __attribute__((noreturn));
xv6_frame *xv6_irq_dispatch(xv6_frame *frame);
void xv6_context_start(xv6_frame *frame) __attribute__((noreturn));
void xv6_raw_putc(int c);
int xv6_raw_getc(void);
void xv6_board_init(void);
void xv6_reboot(void) __attribute__((noreturn));
void xv6_kernel_main(void) __attribute__((noreturn));

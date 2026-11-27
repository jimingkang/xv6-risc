#include "sched.h"
#include "userproc.h"
#include <stdio.h>
#include <string.h>

static xv6_proc procs[XV6_NPROC];
static unsigned char stacks[XV6_NPROC][XV6_STACK_BYTES]
    __attribute__((section(".stacks"), aligned(16)));
static int current = -1;
static volatile uint32_t ticks;
static int started;
static struct { unsigned tick, from, to, a, b, pc; } trace[96];
static unsigned trace_count, trace_active;
void xv6_trace_begin(void) { uint32_t ps=xv6_irq_save(); trace_count=0; trace_active=1; xv6_irq_restore(ps); }
void xv6_trace_dump(void) {
    uint32_t ps=xv6_irq_save(); trace_active=0; xv6_irq_restore(ps);
    puts("TRACE tick from to state2 state3 pc");
    for(unsigned i=0;i<trace_count;++i) printf("%u %u %u %u %u %x\n",trace[i].tick,trace[i].from,trace[i].to,trace[i].a,trace[i].b,trace[i].pc);
}


uint32_t xv6_irq_save(void)
{
    uint32_t ps;
    __asm__ volatile("rsil %0, 15" : "=a"(ps) :: "memory");
    return ps;
}
void xv6_irq_restore(uint32_t ps)
{
    __asm__ volatile("wsr %0, ps; rsync" :: "a"(ps) : "memory");
}
int xv6_pid(void) { return current; }
uint32_t xv6_ticks(void) { return ticks; }
void xv6_yield(void)
{
    uint32_t mask = XV6_YIELD_IRQ;
    __asm__ volatile("wsr %0, intset; rsync" :: "a"(mask) : "memory");
}
static void task_entry(void)
{
    procs[current].entry(procs[current].arg);
    xv6_exit();
}
static void idle(void *arg)
{
    (void)arg;
    for (;;) __asm__ volatile("waiti 0" ::: "memory");
}
void xv6_sched_init(void)
{
    // Stacks are NOLOAD and deliberately initialized here, after leaving ROM's stack.
    memset(stacks, 0xa5, sizeof(stacks));
    if (xv6_spawn("idle", idle, NULL) != 0) for (;;) {}
}
int xv6_spawn(const char *name, void (*entry)(void *), void *arg)
{
    uint32_t ps = xv6_irq_save();
    int slot;
    for (slot = 0; slot < XV6_NPROC; ++slot)
        if (slot != current && (procs[slot].state == UNUSED || (procs[slot].state == ZOMBIE && !xv6_user_task_reserved(slot)))) break;
    if (slot == XV6_NPROC) { xv6_irq_restore(ps); return -1; }
    xv6_proc *p = &procs[slot];
    memset(p, 0, sizeof(*p));
    memset(stacks[slot], 0xa5, sizeof(stacks[slot]));
    p->name = name; p->entry = entry; p->arg = arg;
    uintptr_t top = (uintptr_t)&stacks[slot][XV6_STACK_BYTES] - 16;
    p->frame = (xv6_frame *)(top - sizeof(xv6_frame));
    memset(p->frame, 0, sizeof(*p->frame));
    p->frame->a[1] = top;
    p->frame->pc = (uintptr_t)task_entry;
    p->frame->ps = 0; // kernel mode, call0 (WOE=0), interrupts enabled
    p->state = RUNNABLE;
    xv6_irq_restore(ps);
    return slot;
}
void xv6_sleep(unsigned duration)
{
    if (!duration) { xv6_yield(); return; }
    uint32_t ps = xv6_irq_save();
    xv6_proc *p = &procs[current];
    p->deadline = ticks + duration;
    p->timed = 1; p->channel = NULL; p->state = SLEEPING;
    xv6_yield();
    xv6_irq_restore(ps);
}
void xv6_sleep_channel(const void *channel, uint32_t restore_ps)
{
    xv6_proc *p = &procs[current];
    p->timed = 0; p->channel = channel; p->state = SLEEPING;
    xv6_yield();
    xv6_irq_restore(restore_ps);
}
void xv6_wakeup(const void *channel)
{
    // Caller holds irq exclusion; wakeups are serialized on the single active CPU.
    for (int i = 1; i < XV6_NPROC; ++i) {
        if (procs[i].state == SLEEPING && !procs[i].timed && procs[i].channel == channel) {
            procs[i].channel = NULL; procs[i].state = RUNNABLE;
        }
    }
}
void xv6_exit(void)
{
    (void)xv6_irq_save();
    procs[current].state = ZOMBIE;
    xv6_yield();
    // Restore only interrupt level; all tasks use call0 with PS=0.
    xv6_irq_restore(0);
    for (;;) {}
}
xv6_frame *xv6_irq_dispatch(xv6_frame *frame)
{
    uint32_t pending;
    __asm__ volatile("rsr %0, interrupt" : "=a"(pending));
    int timer = !!(pending & XV6_TIMER_IRQ);
    if (timer) {
        uint32_t now;
        __asm__ volatile("rsr %0, ccount" : "=a"(now));
        uint32_t next = now + XV6_CPU_HZ / XV6_TICK_HZ;
        __asm__ volatile("wsr %0, ccompare1; rsync" :: "a"(next));
        ++ticks;
    }
    uint32_t clear = XV6_YIELD_IRQ;
    __asm__ volatile("wsr %0, intclear" :: "a"(clear) : "memory");
    xv6_proc *old = &procs[current];
    old->frame = frame;
    if (timer) old->timer_runs++;
    if (old->state == RUNNING) old->state = RUNNABLE;
    for (int i = 1; i < XV6_NPROC; ++i) {
        xv6_proc *p = &procs[i];
        if (p->state == SLEEPING && p->timed && (int32_t)(ticks - p->deadline) >= 0) {
            p->timed = 0; p->state = RUNNABLE;
        }
    }
    int next = 0;
    for (int step = 1; step <= XV6_NPROC; ++step) {
        int index = (current + step) % XV6_NPROC;
        if (index && procs[index].state == RUNNABLE) { next = index; break; }
    }
    uint32_t old_pc = frame->pc;
    xv6_user_switch(current, next);
    // Guard both ends of the saved frame before restoring any registers.
    uintptr_t lo = (uintptr_t)stacks[next] + 32;
    uintptr_t hi = (uintptr_t)&stacks[next][XV6_STACK_BYTES];
    int kernel_frame = (uintptr_t)procs[next].frame >= lo && (uintptr_t)(procs[next].frame + 1) <= hi;
    if ((!kernel_frame && !xv6_user_frame_allowed(next, procs[next].frame)) ||
        *(uint32_t *)stacks[next] != 0xa5a5a5a5) {
        extern void panic(const char *);
        panic("task stack overflow");
    }
    if (trace_active && trace_count < 96) {
        trace[trace_count].tick=ticks; trace[trace_count].from=current; trace[trace_count].to=next;
        trace[trace_count].a=procs[2].state; trace[trace_count].b=procs[3].state;
        trace[trace_count++].pc=old_pc;
    }
    current = next;
    procs[next].state = RUNNING;
    procs[next].switches++;
    return procs[next].frame;
}
void xv6_sched_start(void)
{
    (void)xv6_irq_save();
    current = 1; procs[current].state = RUNNING; started = 1;
    uint32_t now;
    __asm__ volatile("rsr %0, ccount" : "=a"(now));
    now += XV6_CPU_HZ / XV6_TICK_HZ;
    __asm__ volatile("wsr %0, ccompare1" :: "a"(now));
    uint32_t mask = XV6_TIMER_IRQ | XV6_YIELD_IRQ;
    __asm__ volatile("wsr %0, intenable; rsync" :: "a"(mask) : "memory");
    xv6_context_start(procs[current].frame);
}
void xv6_sched_dump(void)
{
    static const char *names[] = {"UNUSED", "RUNNABLE", "RUNNING", "SLEEPING", "ZOMBIE"};
    // Copy while excluded, print after re-enabling preemption.
    xv6_proc snapshot[XV6_NPROC];
    uint32_t ps = xv6_irq_save();
    memcpy(snapshot, procs, sizeof(snapshot));
    xv6_irq_restore(ps);
    printf("xv6 scheduler: CPU0, %u Hz, started=%d, tick=%u\n", XV6_TICK_HZ, started, (unsigned)ticks);
    puts("PID Name State Switches TimerPreemptions CPU");
    for (int i = 0; i < XV6_NPROC; ++i) if (snapshot[i].state != UNUSED)
        printf("%d %s %s %u %u 0\n", i, snapshot[i].name,
               names[snapshot[i].state], (unsigned)snapshot[i].switches, (unsigned)snapshot[i].timer_runs);
}
int xv6_proc_stats(int pid, xv6_proc *out)
{
    if (pid < 0 || pid >= XV6_NPROC) return -1;
    uint32_t ps = xv6_irq_save();
    *out = procs[pid];
    xv6_irq_restore(ps);
    return 0;
}

uintptr_t xv6_task_stack_top(int pid)
{ return (uintptr_t)&stacks[pid][XV6_STACK_BYTES] - 16; }
void xv6_reap_task(int pid)
{
    if (pid <= 1 || pid >= XV6_NPROC || pid == current || procs[pid].state != ZOMBIE) {
        extern void panic(const char *); panic("invalid task reap");
    }
    procs[pid].state = UNUSED;
}

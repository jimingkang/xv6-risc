#include "xfs.h"
#include "sched.h"
#include "shell_parse.h"
#include "userproc.h"

extern const uchar rootfs_start[], rootfs_end[];
extern void xv6_busy_worker(void *arg);
extern unsigned xv6_mutex_wait_count(void);
static char cwd[128] = "/";
typedef struct { volatile uint32_t iterations, stop, errors; } worker_record;
static worker_record workers[2];
static xv6_mutex demo_mutex;
static volatile unsigned demo_value, demo_done;

static void mutex_worker(void *arg)
{
    (void)arg;
    for (int i = 0; i < 4; ++i) {
        xv6_mutex_lock(&demo_mutex);
        unsigned value = demo_value;
        xv6_sleep(2); // force a second task to block on the mutex's sleep channel
        demo_value = value + 1;
        xv6_mutex_unlock(&demo_mutex);
    }
    uint32_t ps = xv6_irq_save(); ++demo_done; xv6_irq_restore(ps);
}
static int sched_test(void)
{
    xv6_trace_begin();
    memset(workers, 0, sizeof(workers));
    int ids[2];
    ids[0] = xv6_spawn("busy-A", xv6_busy_worker, &workers[0]);
    ids[1] = xv6_spawn("busy-B", xv6_busy_worker, &workers[1]);
    if (ids[0] < 0 || ids[1] < 0) panic("schedtest spawn");
    uint32_t start = xv6_ticks();
    xv6_sleep(30);
    workers[0].stop = workers[1].stop = 1;
    for (unsigned i = 0; i < 20; ++i) {
        xv6_proc a, b;
        xv6_proc_stats(ids[0], &a); xv6_proc_stats(ids[1], &b);
        if (a.state == ZOMBIE && b.state == ZOMBIE) break;
        xv6_sleep(1);
    }
    int passed = 1;
    for (int i = 0; i < 2; ++i) {
        xv6_proc p; xv6_proc_stats(ids[i], &p);
        printf("busy-%c iterations=%u timer=%u switches=%u errors=%u state=%d\n",
               'A' + i, (unsigned)workers[i].iterations, (unsigned)p.timer_runs, (unsigned)p.switches, (unsigned)workers[i].errors, p.state);
        if (workers[i].iterations < 1000 || workers[i].errors || p.timer_runs < 2 || p.state != ZOMBIE) passed = 0;
    }
    if (!passed) { xv6_trace_dump(); return -1; }
    xv6_mutex_init(&demo_mutex); demo_value = demo_done = 0;
    unsigned waits = xv6_mutex_wait_count();
    if (xv6_spawn("lock-A", mutex_worker, NULL) < 0 || xv6_spawn("lock-B", mutex_worker, NULL) < 0) panic("mutex test spawn");
    uint32_t deadline = xv6_ticks() + 200;
    while (demo_done < 2 && (int32_t)(xv6_ticks() - deadline) < 0) xv6_sleep(1);
    printf("mutex value=%u completed=%u channel-waits=%u elapsed-ticks=%u\n",
           demo_value, demo_done, xv6_mutex_wait_count() - waits, (unsigned)(xv6_ticks() - start));
    if (demo_done != 2 || demo_value != 8 || xv6_mutex_wait_count() == waits) return -1;
    puts("schedtest: PASS (timer preemption, register context, sleep/wakeup, exit, mutex contention)");
    return 0;
}

static int process_test(void)
{
    char *hello[]={"/bin/hello","argument-check"};
    char *fork[]={"/bin/forktest"};
    char *replace[]={"/bin/execdemo"};
    char *fault[]={"/bin/fault"};
    char *bad[]={"/README"};
    if (xv6_user_run(1,bad)!=-1 || xv6_user_run(2,hello)!=0 ||
        xv6_user_run(1,fork)!=0 || xv6_user_run(1,replace)!=23 || xv6_user_run(1,fault)!=128) return -1;
    puts("proctest: PASS (ELF exec, syscall, fork snapshots, FD sharing, wait, fault exit)");
    return 0;
}

static int list_entry(const char *name, uint inum, void *arg)
{ (void)arg; printf("%u %s\n", inum, name); return 0; }
static int cat_file(const char *path)
{
    xfs_file f;
    if (xfs_open(&f, path, XFS_READ)) return -1;
    char data[128]; int n;
    while ((n = xfs_read(&f, data, sizeof(data))) > 0) for (int i = 0; i < n; ++i) putchar(data[i]);
    xfs_close(&f); return n < 0 ? -1 : 0;
}
static void help(void)
{
    puts("help | uname | tasks (ps) | schedtest | proctest | selftest | uptime | sleep MS | reboot");
    puts("pwd | cd PATH | ls [PATH] | cat PATH | stat PATH | mkdir PATH | rm PATH");
    puts("write PATH TEXT | append PATH TEXT | ln OLD NEW");
    puts("exec /bin/hello [ARGS] | exec /bin/forktest | exec /bin/execdemo\nCPU0 native scheduler; two snapshot processes, no hardware memory isolation.");
}
static int run(int argc, char **argv)
{
    const char *cmd = argv[0];
    if (!strcmp(cmd, "help") && argc == 1) { help(); return 0; }
    if (!strcmp(cmd, "uname") && argc == 1) { puts("esp-xv6 M3 Xtensa-call0 native-processes no-FreeRTOS CPU0"); return 0; }
    if ((!strcmp(cmd, "tasks") || !strcmp(cmd, "ps")) && argc == 1) { xv6_sched_dump(); xv6_user_dump(); return 0; }
    if (!strcmp(cmd, "proctest") && argc == 1) return process_test();
    if (!strcmp(cmd, "exec") && argc >= 2) return xv6_user_run(argc - 1, argv + 1) < 0 ? -1 : 0;
    if (!strcmp(cmd, "schedtest") && argc == 1) return sched_test();
    if (!strcmp(cmd, "selftest") && argc == 1) return xfs_selftest();
    if (!strcmp(cmd, "pwd") && argc == 1) { puts(cwd); return 0; }
    if (!strcmp(cmd, "uptime") && argc == 1) { printf("%u ticks / %u ms\n", (unsigned)xv6_ticks(), (unsigned)(xv6_ticks() * 10)); return 0; }
    if (!strcmp(cmd, "reboot") && argc == 1) xv6_reboot();
    if (!strcmp(cmd, "sleep") && argc == 2) {
        unsigned ms = 0;
        if (!argv[1][0]) return -1;
        for (const char *p = argv[1]; *p; ++p) {
            if (*p < '0' || *p > '9' || ms > 60000) return -1;
            ms = ms * 10 + *p - '0';
        }
        if (ms > 60000) return -1;
        xv6_sleep((ms + 9) / 10); return 0;
    }
    char path[128], other[128];
    if (shell_path(cwd, argc > 1 ? argv[1] : ".", path, sizeof(path))) return -1;
    if (!strcmp(cmd, "ls") && argc <= 2) return xfs_list(path, list_entry, NULL);
    if (!strcmp(cmd, "cat") && argc == 2) return cat_file(path);
    if (!strcmp(cmd, "mkdir") && argc == 2) return xfs_mkdir(path);
    if (!strcmp(cmd, "rm") && argc == 2) {
        size_t n = strlen(path);
        if (!strcmp(path, cwd) || (!strncmp(path, cwd, n) && cwd[n] == '/')) return -1;
        return xfs_unlink(path);
    }
    if (!strcmp(cmd, "cd") && argc == 2) {
        struct xv6_stat st;
        if (xfs_stat(path, &st) || st.type != T_DIR) return -1;
        strcpy(cwd, path); return 0;
    }
    if (!strcmp(cmd, "stat") && argc == 2) {
        struct xv6_stat st;
        if (xfs_stat(path, &st)) return -1;
        printf("inode=%u type=%d links=%d size=%llu\n", st.ino, st.type, st.nlink, st.size); return 0;
    }
    if (!strcmp(cmd, "ln") && argc == 3) {
        if (shell_path(cwd, argv[2], other, sizeof(other))) return -1;
        return xfs_link(path, other);
    }
    if ((!strcmp(cmd, "write") || !strcmp(cmd, "append")) && argc >= 3) {
        xfs_file f;
        unsigned flags = XFS_WRITE | XFS_CREATE | (!strcmp(cmd, "append") ? XFS_APPEND : XFS_TRUNC);
        if (xfs_open(&f, path, flags)) return -1;
        int ok = 1;
        for (int i = 2; i < argc; ++i) {
            if (i > 2 && xfs_write(&f, " ", 1) != 1) ok = 0;
            if (xfs_write(&f, argv[i], strlen(argv[i])) != (int)strlen(argv[i])) ok = 0;
        }
        if (xfs_write(&f, "\n", 1) != 1) ok = 0;
        xfs_close(&f); return ok ? 0 : -1;
    }
    puts("Unknown command or wrong arguments. Type help."); return -1;
}
static void shell(void *arg)
{
    (void)arg;
    help();
    char line[256]; char *argv[16];
    int skip_lf = 0;
    for (;;) {
        printf("xv6:%s$ ", cwd);
        unsigned used = 0; int overflow = 0;
        for (;;) {
            int c = xv6_raw_getc();
            if (c < 0) { xv6_sleep(1); continue; }
            if (skip_lf && c == '\n') { skip_lf = 0; continue; }
            skip_lf = 0;
            if (c == '\r' || c == '\n') { skip_lf = c == '\r'; puts(""); break; }
            if (c == 3) { used = 0; overflow = 0; puts("^C"); printf("xv6:%s$ ", cwd); }
            else if (c == 8 || c == 127) { if (used && !overflow) { --used; printf("\b \b"); } }
            else if (c >= 32 && c < 127) {
                if (used + 1 < sizeof(line) && !overflow) { line[used++] = c; putchar(c); }
                else overflow = 1;
            }
        }
        if (overflow) { puts("Input too long; discarded."); continue; }
        line[used] = 0;
        int argc = shell_split(line, argv, 16);
        if (argc < 0) puts("Parse error.");
        else if (argc && run(argc, argv)) puts("Command failed.");
    }
}
void xv6_kernel_main(void)
{
    xv6_board_init();
    puts("\nesp-xv6 M3: native user processes / ELF exec / snapshot fork");
    puts("FreeRTOS is NOT linked or started. CPU0=80MHz, CPU1 held stalled.");
    puts("Native vectors + CCOMPARE1 timer + round-robin scheduler, 100Hz.");
    puts("Internal-RAM stacks/disk; PSRAM and application watchdogs not enabled in M3.");
    if (xfs_mount(rootfs_start, rootfs_end - rootfs_start)) panic("rootfs mount");
    puts("rootfs mounted: 96 KiB (ELF programs in /bin)");
    xv6_user_init();
    xv6_sched_init();
    if (xv6_spawn("shell", shell, NULL) != 1) panic("shell spawn");
    xv6_sched_start();
}

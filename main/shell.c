#include "xfs.h"
#include "shell_parse.h"
#include <stdlib.h>
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"

static char cwd[128] = "/";

static int read_line(char *line, size_t size)
{
    static int skip_lf;
    size_t n = 0;
    int overflow = 0;
    for (;;) {
        unsigned char c;
        if (uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY) != 1) continue;
        if (skip_lf && c == '\n') { skip_lf = 0; continue; }
        skip_lf = 0;
        if (c == '\r' || c == '\n') {
            skip_lf = (c == '\r');
            puts("");
            line[n] = 0;
            return overflow ? -1 : (int)n;
        }
        if (c == 3) { n = 0; overflow = 0; puts("^C"); printf("xv6:%s$ ", cwd); continue; }
        if (c == 127 || c == 8) {
            if (n && !overflow) { --n; printf("\b \b"); }
        } else if (c >= 32 && c < 127) {
            if (n + 1 < size && !overflow) { line[n++] = c; putchar(c); }
            else overflow = 1;
        }
    }
}

static const char *state_name(eTaskState s)
{
    switch (s) {
    case eRunning: return "Running";
    case eReady: return "Ready";
    case eBlocked: return "Blocked";
    case eSuspended: return "Suspended";
    case eDeleted: return "Deleted";
    default: return "Unknown";
    }
}
static void print_tasks(void)
{
    UBaseType_t capacity = uxTaskGetNumberOfTasks() + 8;
    TaskStatus_t *tasks = calloc(capacity, sizeof(*tasks));
    if (!tasks) { puts("tasks: allocation failed"); return; }
    UBaseType_t count = uxTaskGetSystemState(tasks, capacity, NULL);
    TaskHandle_t running[configNUMBER_OF_CORES];
    for (int c = 0; c < configNUMBER_OF_CORES; ++c) running[c] = xTaskGetCurrentTaskHandleForCore(c);
    printf("%u tasks (FreeRTOS; CPU samples are approximate)\n", (unsigned)count);
    printf("%-18s %-5s %-10s %-8s %s\n", "Name", "Prio", "State", "Affinity", "CPU(sample)");
    for (UBaseType_t i = 0; i < count; ++i) {
        char affinity[12] = "Any", cpu[12] = "-";
        if (tasks[i].xCoreID != tskNO_AFFINITY) snprintf(affinity, sizeof(affinity), "%d", (int)tasks[i].xCoreID);
        for (int c = 0; c < configNUMBER_OF_CORES; ++c) {
            if (running[c] == tasks[i].xHandle) snprintf(cpu, sizeof(cpu), "%d", c);
        }
        printf("%-18s %-5u %-10s %-8s %s\n", tasks[i].pcTaskName,
               (unsigned)tasks[i].uxCurrentPriority, state_name(tasks[i].eCurrentState), affinity, cpu);
    }
    free(tasks);
}
static int list_entry(const char *name, uint inum, void *arg)
{
    (void)arg;
    printf("%5u  %s\n", inum, name);
    return 0;
}
static int cat_file(const char *path)
{
    xfs_file f;
    if (xfs_open(&f, path, XFS_READ)) return -1;
    char data[256];
    int n;
    while ((n = xfs_read(&f, data, sizeof(data))) > 0) fwrite(data, 1, n, stdout);
    xfs_close(&f);
    return n < 0 ? -1 : 0;
}
static int write_file(const char *path, char **argv, int argc, int append)
{
    xfs_file f;
    unsigned flags = XFS_WRITE | XFS_CREATE | (append ? XFS_APPEND : XFS_TRUNC);
    if (xfs_open(&f, path, flags)) return -1;
    int result = 0;
    for (int i = 2; i < argc; ++i) {
        if ((i > 2 && xfs_write(&f, " ", 1) != 1) ||
            xfs_write(&f, argv[i], strlen(argv[i])) != (int)strlen(argv[i])) { result = -1; break; }
    }
    if (!result && xfs_write(&f, "\n", 1) != 1) result = -1;
    xfs_close(&f);
    return result;
}
static void help(void)
{
    puts("help | uname | tasks (ps) | mem | uptime | sleep MS | selftest | reboot");
    puts("pwd | cd PATH | ls [PATH] | cat PATH | stat PATH");
    puts("mkdir PATH | rm PATH | ln OLD NEW | write PATH TEXT | append PATH TEXT");
    puts("Quotes and backslash supported. No pipes, redirection, fork or ELF execution.");
    puts("RAM filesystem: changes are lost on reboot. Components limited to 14 bytes.");
}
static int execute(int argc, char **argv)
{
    const char *cmd = argv[0];
    if (!strcmp(cmd, "help") && argc == 1) { help(); return 0; }
    if (!strcmp(cmd, "uname") && argc == 1) { puts("esp-xv6 M1 esp32 Xtensa-LX6 IDF/FreeRTOS hosted port"); return 0; }
    if ((!strcmp(cmd, "tasks") || !strcmp(cmd, "ps")) && argc == 1) { print_tasks(); return 0; }
    if (!strcmp(cmd, "pwd") && argc == 1) { puts(cwd); return 0; }
    if (!strcmp(cmd, "selftest") && argc == 1) return xfs_selftest();
    if (!strcmp(cmd, "reboot") && argc == 1) { esp_restart(); return 0; }
    if (!strcmp(cmd, "uptime") && argc == 1) { printf("%llu ms\n", (unsigned long long)(esp_timer_get_time() / 1000)); return 0; }
    if (!strcmp(cmd, "mem") && argc == 1) {
        printf("Internal free/largest: %u / %u bytes\nPSRAM free/largest: %u / %u bytes\n",
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
               (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
               (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        return 0;
    }
    if (!strcmp(cmd, "sleep") && argc == 2) {
        char *end;
        unsigned long ms = strtoul(argv[1], &end, 10);
        if (!argv[1][0] || *end || argv[1][0] == '-' || ms > 60000) return -1;
        TickType_t ticks = pdMS_TO_TICKS(ms);
        if (ms && !ticks) ticks = 1;
        if (ticks) vTaskDelay(ticks); else taskYIELD();
        return 0;
    }
    char path[128], other[128];
    if (shell_path(cwd, argc > 1 ? argv[1] : ".", path, sizeof(path))) return -1;
    if (!strcmp(cmd, "ls") && argc <= 2) return xfs_list(path, list_entry, NULL);
    if (!strcmp(cmd, "cd") && argc == 2) {
        struct xv6_stat st;
        if (xfs_stat(path, &st) || st.type != T_DIR) return -1;
        strcpy(cwd, path); return 0;
    }
    if (!strcmp(cmd, "cat") && argc == 2) return cat_file(path);
    if (!strcmp(cmd, "mkdir") && argc == 2) return xfs_mkdir(path);
    if (!strcmp(cmd, "rm") && argc == 2) {
        // Do not remove the shell's current directory or one of its ancestors.
        size_t n = strlen(path);
        if (!strcmp(path, cwd) || (!strncmp(path, cwd, n) && cwd[n] == '/')) return -1;
        return xfs_unlink(path);
    }
    if (!strcmp(cmd, "stat") && argc == 2) {
        struct xv6_stat st;
        if (xfs_stat(path, &st)) return -1;
        printf("inode=%u type=%d links=%d size=%llu\n", st.ino, st.type, st.nlink, (unsigned long long)st.size);
        return 0;
    }
    if (!strcmp(cmd, "ln") && argc == 3) {
        if (shell_path(cwd, argv[2], other, sizeof(other))) return -1;
        return xfs_link(path, other);
    }
    if ((!strcmp(cmd, "write") || !strcmp(cmd, "append")) && argc >= 3)
        return write_file(path, argv, argc, !strcmp(cmd, "append"));
    puts("Unknown command or wrong arguments. Type help.");
    return -1;
}

void xv6_shell(void)
{
    help();
    char line[256];
    char *argv[16];
    for (;;) {
        printf("xv6:%s$ ", cwd);
        if (read_line(line, sizeof(line)) < 0) { puts("Input too long; command discarded."); continue; }
        int argc = shell_split(line, argv, 16);
        if (argc < 0) puts("Parse error: check quotes, escapes and argument count.");
        else if (argc && execute(argc, argv)) puts("Command failed.");
    }
}

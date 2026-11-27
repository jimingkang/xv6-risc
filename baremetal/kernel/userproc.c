#include "userproc.h"
#include "xfs.h"

#define U_FDS 8
#define U_FILES 8
enum { U_FREE, U_LOADING, U_LIVE, U_ZOMBIE };
typedef struct {
    int state, pid, parent, task, status;
    char name[16];
    xv6_frame saved;
    int fds[U_FDS];
} user_proc;
static user_proc users[U_MAXPROC];
static _Alignas(16) unsigned char memory[U_MAXPROC][U_MEM_SIZE];
static uint32_t code_store[U_MAXPROC][U_CODE_SIZE / 4]
    __attribute__((section(".user_text_store"), aligned(16)));
static uint32_t code_scratch[U_CODE_SIZE / 4]
    __attribute__((section(".user_text_scratch"), aligned(16)));
static unsigned char data_scratch[U_DATA_SIZE]
    __attribute__((section(".exec_scratch"), aligned(16)));
static struct { int refs; xfs_file file; } files[U_FILES];
static int task_map[XV6_NPROC];
static int initialized, resident = -1, next_pid = 1, wait_event;
static xv6_mutex exec_lock;
uintptr_t xv6_user_kernel_sp;

static void words_copy(volatile uint32_t *dst, const volatile uint32_t *src, unsigned count)
{ while (count--) *dst++ = *src++; }
static void activate(int slot)
{
    if (resident == slot) return;
    memcpy((void *)(uintptr_t)U_BASE, memory[slot], U_MEM_SIZE);
    words_copy((void *)(uintptr_t)U_CODE, code_store[slot], U_CODE_SIZE / 4);
    __asm__ volatile("memw; isync" ::: "memory");
    resident = slot;
}
void xv6_user_init(void)
{
    for (int i = 0; i < XV6_NPROC; ++i) task_map[i] = -1;
    xv6_mutex_init(&exec_lock);
    initialized = 1;
}
int xv6_user_task_reserved(int task)
{ return initialized && task >= 0 && task < XV6_NPROC && task_map[task] >= 0; }
int xv6_user_frame_allowed(int task, const xv6_frame *frame)
{
    uintptr_t ptr = (uintptr_t)frame;
    return xv6_user_task_reserved(task) && ptr >= U_BASE + U_DATA_SIZE + 32 &&
           ptr <= U_END - sizeof(*frame);
}
void xv6_user_switch(int old_task, int new_task)
{
    if (!initialized) return;
    int old = old_task >= 0 ? task_map[old_task] : -1;
    int next = task_map[new_task];
    if (old >= 0 && resident == old) memcpy(memory[old], (void *)(uintptr_t)U_BASE, U_MEM_SIZE);
    if (next >= 0) {
        activate(next);
        xv6_user_kernel_sp = xv6_task_stack_top(new_task);
    }
}
static int current_slot(void)
{
    int task = xv6_pid();
    return task >= 0 && task < XV6_NPROC ? task_map[task] : -1;
}
static int user_range(uintptr_t ptr, unsigned n)
{ return ptr >= U_BASE && ptr <= U_END && n <= U_END - ptr; }
static int user_string(uintptr_t ptr, char *dst, unsigned cap)
{
    for (unsigned i = 0; i < cap; ++i) {
        if (!user_range(ptr + i, 1)) return -1;
        dst[i] = *(const char *)(ptr + i);
        if (!dst[i]) return 0;
    }
    return -1;
}
static int file_read_at(xfs_file *f, void *dst, unsigned off, unsigned n)
{ f->offset = off; return xfs_read(f, dst, n) == (int)n ? 0 : -1; }

// Stage code and data completely before replacing a live image. A failed exec
// leaves the old RAM, PC, file descriptors and PID unchanged.
static int load_image(int slot, const char *path, int argc, char args[U_MAXARGS][U_ARG_BYTES])
{
    if (path[0] != '/' || argc < 1 || argc > U_MAXARGS) return -1;
    xv6_mutex_lock(&exec_lock);
    xfs_file f = {0};
    struct xv6_stat st;
    u_elf_header eh;
    u_elf_phdr ph[4];
    u_elf_layout layout;
    int ok = -1;
    if (xfs_stat(path, &st) || st.type != T_FILE || st.size > 32768 ||
        xfs_open(&f, path, XFS_READ) || file_read_at(&f, &eh, 0, sizeof(eh))) goto done;
    if (!eh.phnum || eh.phnum > 4 || eh.phoff > st.size ||
        eh.phnum * sizeof(*ph) > st.size - eh.phoff ||
        file_read_at(&f, ph, eh.phoff, eh.phnum * sizeof(*ph)) ||
        xv6_user_elf_check(&eh, ph, st.size, &layout)) goto done;
    uint32_t note[6];
    if (file_read_at(&f, note, layout.note.offset, sizeof(note)) ||
        xv6_user_abi_check(note)) goto done;
    // Both staging buffers are outside the active user window and snapshots.
    memset(data_scratch, 0, sizeof(data_scratch));
    if (file_read_at(&f, data_scratch, layout.data.offset, layout.data.filesz)) goto done;
    _Alignas(4) unsigned char chunk[256];
    for (unsigned off = 0; off < U_CODE_SIZE; off += sizeof(chunk)) {
        memset(chunk, 0, sizeof(chunk));
        unsigned n = off < layout.code.filesz ? layout.code.filesz - off : 0;
        if (n > sizeof(chunk)) n = sizeof(chunk);
        if (n && file_read_at(&f, chunk, layout.code.offset + off, n)) goto done;
        words_copy(code_scratch + off / 4, (uint32_t *)chunk, sizeof(chunk) / 4);
    }
    // Close before commit: closing can block, while commit must be atomic.
    xfs_close(&f);
    uint32_t ps = xv6_irq_save();
    memset(memory[slot], 0, U_MEM_SIZE);
    memcpy(memory[slot], data_scratch, U_DATA_SIZE);
    words_copy(code_store[slot], code_scratch, U_CODE_SIZE / 4);
    uintptr_t sp = U_END - 16;
    uintptr_t arg_ptrs[U_MAXARGS + 1] = {0};
    for (int i = argc - 1; i >= 0; --i) {
        size_t n = strlen(args[i]) + 1;
        sp -= n;
        memcpy(memory[slot] + sp - U_BASE, args[i], n);
        arg_ptrs[i] = sp;
    }
    sp = (sp - (argc + 1) * sizeof(uintptr_t)) & ~(uintptr_t)15;
    memcpy(memory[slot] + sp - U_BASE, arg_ptrs, (argc + 1) * sizeof(uintptr_t));
    user_proc *u = &users[slot];
    memset(&u->saved, 0, sizeof(u->saved));
    u->saved.a[1] = sp - 16;
    u->saved.a[2] = argc;
    u->saved.a[3] = sp;
    u->saved.pc = layout.entry;
    u->saved.ps = 0x20; // PS.UM: route application exceptions to UserExceptionVector.
    const char *base = path;
    for (const char *p = path; *p; ++p) if (*p == '/') base = p + 1;
    strncpy(u->name, base, sizeof(u->name) - 1); u->name[sizeof(u->name) - 1] = 0;
    if (resident == slot) resident = -1;
    if (current_slot() == slot) activate(slot);
    xv6_irq_restore(ps);
    ok = 0;
done:
    xfs_close(&f);
    xv6_mutex_unlock(&exec_lock);
    return ok;
}
static void user_start(void *arg)
{
    int slot = (intptr_t)arg;
    xv6_irq_save();
    activate(slot);
    xv6_context_start(&users[slot].saved);
}
static int alloc_user(int parent)
{
    for (int i = 0; i < U_MAXPROC; ++i) if (users[i].state == U_FREE) {
        memset(&users[i], 0, sizeof(users[i]));
        users[i].state = U_LOADING;
        users[i].pid = next_pid++;
        users[i].parent = parent;
        users[i].task = -1;
        for (int fd = 0; fd < U_FDS; ++fd) users[i].fds[fd] = -1;
        return i;
    }
    return -1;
}
static int start_user(int slot)
{
    int task = xv6_spawn(users[slot].name, user_start, (void *)(intptr_t)slot);
    if (task < 0) return -1;
    users[slot].task = task;
    task_map[task] = slot;
    users[slot].state = U_LIVE;
    return task;
}
static int parent_id(void)
{
    int slot = current_slot();
    return slot >= 0 ? users[slot].pid : -(xv6_pid() + 1);
}
static int wait_child(int wanted, int *status)
{
    for (;;) {
        uint32_t ps = xv6_irq_save();
        int parent = parent_id(), live = 0;
        for (int i = 0; i < U_MAXPROC; ++i) {
            user_proc *u = &users[i];
            if (u->state == U_FREE || u->parent != parent || (wanted > 0 && wanted != u->pid)) continue;
            if (u->state == U_ZOMBIE) {
                int pid = u->pid, task = u->task;
                *status = u->status;
                task_map[task] = -1;
                xv6_reap_task(task);
                u->state = U_FREE;
                if (resident == i) resident = -1;
                xv6_irq_restore(ps);
                return pid;
            }
            live = 1;
        }
        if (!live) { xv6_irq_restore(ps); return -1; }
        xv6_sleep_channel(&wait_event, ps);
    }
}
static int close_fd(int slot, int fd)
{
    if (fd < 3 || fd >= U_FDS) return -1;
    uint32_t ps = xv6_irq_save();
    int index = users[slot].fds[fd];
    if (index < 0) { xv6_irq_restore(ps); return -1; }
    users[slot].fds[fd] = -1;
    int last = --files[index].refs == 0;
    if (last) files[index].refs = -1; // reserve until blocking close finishes
    xv6_irq_restore(ps);
    if (last) {
        xfs_close(&files[index].file);
        ps = xv6_irq_save(); files[index].refs = 0; xv6_irq_restore(ps);
    }
    return 0;
}
static void user_exit(int status) __attribute__((noreturn));
static void user_exit(int status)
{
    int slot = current_slot();
    for (int fd = 3; fd < U_FDS; ++fd) if (users[slot].fds[fd] >= 0) close_fd(slot, fd);
    uint32_t ps = xv6_irq_save(); (void)ps;
    users[slot].status = status;
    users[slot].state = U_ZOMBIE;
    // Reparent children to the same kernel shell owner, so zombies remain reapable.
    for (int i = 0; i < U_MAXPROC; ++i)
        if (users[i].state != U_FREE && users[i].parent == users[slot].pid) users[i].parent = users[slot].parent;
    xv6_wakeup(&wait_event);
    xv6_exit();
}
static int fork_user(void)
{
    uint32_t ps = xv6_irq_save();
    int parent = current_slot(), child = alloc_user(users[parent].pid);
    if (child < 0) { xv6_irq_restore(ps); return -1; }
    memcpy(memory[parent], (void *)(uintptr_t)U_BASE, U_MEM_SIZE);
    memcpy(memory[child], memory[parent], U_MEM_SIZE);
    words_copy(code_store[child], code_store[parent], U_CODE_SIZE / 4);
    users[child].saved = users[parent].saved;
    users[child].saved.a[2] = 0;
    memcpy(users[child].name, users[parent].name, sizeof(users[child].name));
    if (start_user(child) < 0) { users[child].state = U_FREE; xv6_irq_restore(ps); return -1; }
    for (int fd = 3; fd < U_FDS; ++fd) {
        int index = users[parent].fds[fd];
        users[child].fds[fd] = index;
        if (index >= 0) ++files[index].refs;
    }
    int pid = users[child].pid;
    xv6_irq_restore(ps);
    return pid;
}
static int open_user(int slot, const char *path, unsigned flags)
{
    if (path[0] != '/') return -1;
    uint32_t ps = xv6_irq_save();
    int fd, index;
    for (fd = 3; fd < U_FDS && users[slot].fds[fd] >= 0; ++fd) {}
    for (index = 0; index < U_FILES && files[index].refs != 0; ++index) {}
    if (fd == U_FDS || index == U_FILES) { xv6_irq_restore(ps); return -1; }
    files[index].refs = -1;
    xv6_irq_restore(ps);
    int result = xfs_open(&files[index].file, path, flags);
    ps = xv6_irq_save();
    if (result) files[index].refs = 0;
    else { files[index].refs = 1; users[slot].fds[fd] = index; }
    xv6_irq_restore(ps);
    return result ? -1 : fd;
}
void xv6_user_syscall(xv6_frame *incoming, unsigned cause)
{
    int slot = current_slot();
    if (slot < 0 || !xv6_user_frame_allowed(xv6_pid(), incoming)) panic("invalid user trap frame");
    user_proc *u = &users[slot];
    u->saved = *incoming;
    // We have a private kernel stack now. Clear EXCM/UM, permit timer preemption.
    xv6_irq_restore(0);
    if (cause != 1) {
        printf("user fault pid=%d cause=%u pc=%x\n", u->pid, cause, (unsigned)u->saved.pc);
        user_exit(128 + cause);
    }
    u->saved.pc += 3;
    unsigned number = u->saved.a[2];
    uintptr_t a = u->saved.a[3], b = u->saved.a[4], c = u->saved.a[5];
    int result = -1;
    switch (number) {
    case SYS_EXIT: user_exit((int)a);
    case SYS_GETPID: result = u->pid; break;
    case SYS_GETPPID: result = u->parent > 0 ? u->parent : 0; break;
    case SYS_SLEEP:
        if (a <= 6000) { xv6_sleep(a); result = 0; }
        break;
    case SYS_FORK: result = fork_user(); break;
    case SYS_EXEC: {
        char path[128], args[U_MAXARGS][U_ARG_BYTES]; int argc;
        if (user_string(a, path, sizeof(path))) break;
        for (argc = 0; argc < U_MAXARGS; ++argc) {
            uintptr_t at = b + argc * sizeof(uintptr_t), ptr;
            if (!user_range(at, sizeof(ptr)) || (at & 3)) { argc = -1; break; }
            memcpy(&ptr, (void *)at, sizeof(ptr));
            if (!ptr) break;
            if (user_string(ptr, args[argc], U_ARG_BYTES)) { argc = -1; break; }
        }
        if (argc > 0 && argc < U_MAXARGS && !load_image(slot, path, argc, args)) {
            // The newly installed entry/argv supersede this syscall's return state.
            xv6_irq_save(); activate(slot); xv6_context_start(&u->saved);
        }
        break;
    }
    case SYS_WAIT: {
        if (!user_range(a, sizeof(int)) || (a & 3)) break;
        int status;
        result = wait_child(-1, &status);
        if (result > 0) memcpy((void *)a, &status, sizeof(status));
        break;
    }
    case SYS_OPEN: {
        char path[128];
        if (!user_string(a, path, sizeof(path))) result = open_user(slot, path, b);
        break;
    }
    case SYS_CLOSE: result = close_fd(slot, a); break;
    case SYS_READ:
    case SYS_WRITE:
        if (c > 4096 || !user_range(b, c)) break;
        if (number == SYS_WRITE && (a == 1 || a == 2)) {
            for (unsigned i = 0; i < c; ++i) putchar(((char *)b)[i]);
            result = c;
        } else if (number == SYS_READ && a == 0) result = 0;
        else if (a >= 3 && a < U_FDS && u->fds[a] >= 0) {
            xfs_file *f = &files[u->fds[a]].file;
            result = number == SYS_READ ? xfs_read(f, (void *)b, c) : xfs_write(f, (void *)b, c);
        }
        break;
    default: break;
    }
    xv6_irq_save();
    u->saved.a[2] = result;
    activate(slot);
    xv6_context_start(&u->saved);
}
int xv6_user_run(int argc, char **argv)
{
    if (argc < 1 || argc >= U_MAXARGS) return -1;
    char args[U_MAXARGS][U_ARG_BYTES];
    for (int i = 0; i < argc; ++i) {
        if (strlen(argv[i]) >= U_ARG_BYTES) return -1;
        strcpy(args[i], argv[i]);
    }
    uint32_t ps = xv6_irq_save();
    int slot = alloc_user(parent_id());
    xv6_irq_restore(ps);
    if (slot < 0) return -1;
    if (load_image(slot, argv[0], argc, args)) { users[slot].state = U_FREE; return -1; }
    ps = xv6_irq_save();
    if (start_user(slot) < 0) { users[slot].state = U_FREE; xv6_irq_restore(ps); return -1; }
    int pid = users[slot].pid;
    xv6_irq_restore(ps);
    int status;
    if (wait_child(pid, &status) != pid) return -1;
    int orphan_status;
    while (wait_child(-1, &orphan_status) > 0) {}
    printf("process pid=%d exit=%d\n", pid, status);
    return status;
}
void xv6_user_dump(void)
{
    puts("User PID PPID Task State Image (shared-address-window, no hardware isolation)");
    for (int i = 0; i < U_MAXPROC; ++i) if (users[i].state != U_FREE)
        printf("%d %d %d %d %s\n", users[i].pid, users[i].parent,
               users[i].task, users[i].state, users[i].name);
}

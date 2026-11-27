#include "xv6_port.h"
#include "sched.h"

static _Alignas(16) uchar disk[128 * BSIZE];
static size_t disk_size;
static struct proc fs_context;
static unsigned lock_waits;

void xv6_mutex_init(xv6_mutex *m) { m->owner = -2; }
void xv6_mutex_lock(xv6_mutex *m)
{
    for (;;) {
        uint32_t ps = xv6_irq_save();
        int me = xv6_pid();
        if (m->owner == -2) { m->owner = me; xv6_irq_restore(ps); return; }
        if (m->owner == me || me < 0) panic("recursive or boot mutex contention");
        ++lock_waits;
        // Set sleeping state while interrupts remain masked: no lost wakeup window.
        xv6_sleep_channel(m, ps);
    }
}
void xv6_mutex_unlock(xv6_mutex *m)
{
    uint32_t ps = xv6_irq_save();
    if (m->owner != xv6_pid()) panic("mutex not owned");
    m->owner = -2;
    xv6_wakeup(m);
    xv6_irq_restore(ps);
}
int xv6_mutex_held(xv6_mutex *m) { return m->owner == xv6_pid(); }
unsigned xv6_mutex_wait_count(void) { return lock_waits; }
void initlock(struct spinlock *l, const char *name) { (void)name; xv6_mutex_init(&l->impl); }
void acquire(struct spinlock *l) { xv6_mutex_lock(&l->impl); }
void release(struct spinlock *l) { xv6_mutex_unlock(&l->impl); }
void initsleeplock(struct sleeplock *l, const char *name) { (void)name; xv6_mutex_init(&l->impl); }
void acquiresleep(struct sleeplock *l) { xv6_mutex_lock(&l->impl); }
void releasesleep(struct sleeplock *l) { xv6_mutex_unlock(&l->impl); }
int holdingsleep(struct sleeplock *l) { return xv6_mutex_held(&l->impl); }
struct proc *myproc(void) { return &fs_context; }
int either_copyin(void *dst, int user, uintptr_t src, uint n)
{ if (user || (!src && n)) return -1; memmove(dst, (const void *)src, n); return 0; }
int either_copyout(int user, uintptr_t dst, const void *src, uint n)
{ if (user || (!dst && n)) return -1; memmove((void *)dst, src, n); return 0; }
int xv6_disk_init(const void *image, size_t size)
{
    if (disk_size || size != sizeof(disk)) return -1;
    memcpy(disk, image, size); disk_size = size; return 0;
}
uint xv6_disk_blocks(void) { return disk_size / BSIZE; }
void *xv6_disk_data(void) { return disk; }
void xv6_disk_rw(struct buf *b, int write)
{
    if (b->dev != ROOTDEV || b->blockno >= xv6_disk_blocks()) panic("disk bounds");
    void *p = disk + b->blockno * BSIZE;
    if (write) memcpy(p, b->data, BSIZE); else memcpy(b->data, p, BSIZE);
}

#include "xv6_port.h"
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

static uchar *disk;
static size_t disk_size;
static struct proc fs_context;

_Noreturn void panic(const char *message)
{
    fprintf(stderr, "esp-xv6 panic: %s\n", message);
    abort();
}

void xv6_mutex_init(xv6_mutex *m)
{
#ifdef ESP_PLATFORM
    m->mutex = xSemaphoreCreateMutex();
    if (!m->mutex) panic("mutex allocation");
#else
    if (pthread_mutex_init(&m->mutex, NULL)) panic("mutex init");
    m->held = 0;
#endif
}
void xv6_mutex_lock(xv6_mutex *m)
{
#ifdef ESP_PLATFORM
    if (xSemaphoreTake(m->mutex, portMAX_DELAY) != pdTRUE) panic("mutex take");
#else
    if (pthread_mutex_lock(&m->mutex)) panic("mutex lock");
    m->owner = pthread_self();
    m->held = 1;
#endif
}
void xv6_mutex_unlock(xv6_mutex *m)
{
#ifdef ESP_PLATFORM
    if (xSemaphoreGive(m->mutex) != pdTRUE) panic("mutex give");
#else
    m->held = 0;
    if (pthread_mutex_unlock(&m->mutex)) panic("mutex unlock");
#endif
}
int xv6_mutex_held(xv6_mutex *m)
{
#ifdef ESP_PLATFORM
    return xSemaphoreGetMutexHolder(m->mutex) == xTaskGetCurrentTaskHandle();
#else
    return m->held && pthread_equal(m->owner, pthread_self());
#endif
}
void initlock(struct spinlock *l, const char *name) { (void)name; xv6_mutex_init(&l->impl); }
void acquire(struct spinlock *l) { xv6_mutex_lock(&l->impl); }
void release(struct spinlock *l) { xv6_mutex_unlock(&l->impl); }
void initsleeplock(struct sleeplock *l, const char *name) { (void)name; xv6_mutex_init(&l->impl); }
void acquiresleep(struct sleeplock *l) { xv6_mutex_lock(&l->impl); }
void releasesleep(struct sleeplock *l) { xv6_mutex_unlock(&l->impl); }
int holdingsleep(struct sleeplock *l) { return xv6_mutex_held(&l->impl); }
struct proc *myproc(void) { return &fs_context; }

// There is no user address space. Reject requests claiming to be user copies.
int either_copyin(void *dst, int user, uintptr_t src, uint n)
{
    if (user || (!src && n)) return -1;
    memmove(dst, (const void *)src, n);
    return 0;
}
int either_copyout(int user, uintptr_t dst, const void *src, uint n)
{
    if (user || (!dst && n)) return -1;
    memmove((void *)dst, src, n);
    return 0;
}

int xv6_disk_init(const void *image, size_t size)
{
    if (disk || size % BSIZE || size < 64 * BSIZE) return -1;
#ifdef ESP_PLATFORM
    disk = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!disk) disk = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    disk = malloc(size);
#endif
    if (!disk) return -1;
    disk_size = size;
    memcpy(disk, image, size);
    return 0;
}
uint xv6_disk_blocks(void) { return disk_size / BSIZE; }
void *xv6_disk_data(void) { return disk; }
void xv6_disk_rw(struct buf *b, int write)
{
    if (b->dev != ROOTDEV || b->blockno >= xv6_disk_blocks()) panic("disk bounds");
    void *block = disk + (size_t)b->blockno * BSIZE;
    if (write) memcpy(block, b->data, BSIZE);
    else memcpy(b->data, block, BSIZE);
}

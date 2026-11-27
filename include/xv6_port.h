#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "fs_format.h"

typedef unsigned char uchar;
typedef uint64_t uint64;
#define ROOTDEV 1
#define NINODE 24
#define MAXOPBLOCKS 10
#define LOGBLOCKS 30
// Must exceed the maximum pinned log blocks plus temporary commit buffers.
#define NBUF 34
#define T_DIR 1
#define T_FILE 2
#define T_DEVICE 3

#if defined(XV6_BAREMETAL)
typedef struct { int owner; } xv6_mutex;
#elif defined(ESP_PLATFORM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
typedef struct { SemaphoreHandle_t mutex; } xv6_mutex;
#else
#include <pthread.h>
typedef struct { pthread_mutex_t mutex; pthread_t owner; int held; } xv6_mutex;
#endif

// Task locks: FreeRTOS mutexes in M1, native sleep-channel mutexes in baremetal M2.
struct spinlock { xv6_mutex impl; };
struct sleeplock { xv6_mutex impl; };
struct inode {
    uint dev, inum;
    int ref;
    struct sleeplock lock;
    int valid;
    short type, major, minor, nlink;
    uint size, addrs[NDIRECT + 1];
};
struct buf {
    int valid, disk;
    uint dev, blockno;
    struct sleeplock lock;
    uint refcnt;
    struct buf *prev, *next;
    _Alignas(4) uchar data[BSIZE];
};
struct xv6_stat { int dev; uint ino; short type, nlink; uint64 size; };
struct proc { struct inode *cwd; };

void xv6_mutex_init(xv6_mutex *m);
void xv6_mutex_lock(xv6_mutex *m);
void xv6_mutex_unlock(xv6_mutex *m);
int xv6_mutex_held(xv6_mutex *m);
void initlock(struct spinlock *, const char *);
void acquire(struct spinlock *);
void release(struct spinlock *);
void initsleeplock(struct sleeplock *, const char *);
void acquiresleep(struct sleeplock *);
void releasesleep(struct sleeplock *);
int holdingsleep(struct sleeplock *);
_Noreturn void panic(const char *message);
struct proc *myproc(void);
int either_copyin(void *dst, int user, uintptr_t src, uint n);
int either_copyout(int user, uintptr_t dst, const void *src, uint n);

int xv6_disk_init(const void *image, size_t size);
uint xv6_disk_blocks(void);
void xv6_disk_rw(struct buf *, int write);
void *xv6_disk_data(void); // Host tests only; do not access behind the cache on device.
void binit(void);
struct buf *bread(uint dev, uint blockno);
void bwrite(struct buf *);
void brelse(struct buf *);
void bpin(struct buf *);
void bunpin(struct buf *);
void initlog(int dev, struct superblock *);
void begin_op(void);
void end_op(void);
void log_write(struct buf *);
void iinit(void);
void fsinit(int dev);
struct inode *ialloc(uint dev, short type);
struct inode *idup(struct inode *);
void iupdate(struct inode *);
void ilock(struct inode *);
void iunlock(struct inode *);
void iput(struct inode *);
void iunlockput(struct inode *);
void ireclaim(int dev);
void itrunc(struct inode *);
void stati(struct inode *, struct xv6_stat *);
int readi(struct inode *, int user, uintptr_t dst, uint off, uint n);
int writei(struct inode *, int user, uintptr_t src, uint off, uint n);
struct inode *dirlookup(struct inode *, char *, uint *);
int dirlink(struct inode *, char *, uint);
int namecmp(const char *, const char *);
struct inode *namei(char *);
struct inode *nameiparent(char *, char *);

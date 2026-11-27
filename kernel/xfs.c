#include "xfs.h"
#include <limits.h>

static xv6_mutex api_lock;
static int mounted;

static int valid_path(const char *p)
{
    // Reject long components instead of xv6's historical silent truncation.
    if (!p || *p != '/' || strlen(p) >= 128) return 0;
    unsigned len = 0;
    for (; *p; ++p) {
        if (*p == '/') len = 0;
        else if (++len > DIRSIZ) return 0;
    }
    return 1;
}

static void enter(void) { xv6_mutex_lock(&api_lock); begin_op(); }
static void leave(void) { end_op(); xv6_mutex_unlock(&api_lock); }

int xfs_mount(const void *image, size_t size)
{
    if (mounted || !image || size < 2 * BSIZE) return -1;
    struct superblock sb;
    memcpy(&sb, (const uchar *)image + BSIZE, sizeof(sb));
    uint64 inode_end = (uint64)sb.inodestart + (sb.ninodes + IPB - 1) / IPB;
    uint64 bitmap_end = (uint64)sb.bmapstart + (sb.size + BPB - 1) / BPB;
    if (sb.magic != FSMAGIC || sb.size != size / BSIZE || sb.ninodes < 2 ||
        sb.nlog != LOGBLOCKS + 1 || sb.logstart != 2 ||
        sb.inodestart != sb.logstart + sb.nlog || inode_end > sb.bmapstart ||
        bitmap_end >= sb.size || sb.nblocks != sb.size - bitmap_end) return -1;
    if (xv6_disk_init(image, size)) return -1;
    xv6_mutex_init(&api_lock);
    binit();
    iinit();
    fsinit(ROOTDEV);
    myproc()->cwd = namei("/");
    if (!myproc()->cwd) panic("root inode");
    mounted = 1;
    return 0;
}

// Derived from xv6 sysfile.c:create; called inside a serialized transaction.
static struct inode *create(const char *path, short type)
{
    char name[DIRSIZ];
    struct inode *parent = nameiparent((char *)path, name);
    if (!parent) return NULL;
    ilock(parent);
    struct inode *ip = dirlookup(parent, name, NULL);
    if (ip) {
        iunlockput(parent);
        ilock(ip);
        if (type == T_FILE && ip->type == T_FILE) return ip;
        iunlockput(ip);
        return NULL;
    }
    ip = ialloc(parent->dev, type);
    if (!ip) { iunlockput(parent); return NULL; }
    ilock(ip);
    ip->nlink = 1;
    iupdate(ip);
    if (type == T_DIR &&
        (dirlink(ip, ".", ip->inum) || dirlink(ip, "..", parent->inum))) goto fail;
    if (dirlink(parent, name, ip->inum)) goto fail;
    if (type == T_DIR) { parent->nlink++; iupdate(parent); }
    iunlockput(parent);
    return ip;
fail:
    ip->nlink = 0;
    iupdate(ip);
    iunlockput(ip);
    iunlockput(parent);
    return NULL;
}

int xfs_open(xfs_file *f, const char *path, unsigned flags)
{
    if (!mounted || !f || !valid_path(path) || !(flags & (XFS_READ | XFS_WRITE)) ||
        ((flags & (XFS_TRUNC | XFS_APPEND | XFS_CREATE)) && !(flags & XFS_WRITE))) return -1;
    *f = (xfs_file){0};
    enter();
    struct inode *ip;
    if (flags & XFS_CREATE) ip = create(path, T_FILE);
    else { ip = namei((char *)path); if (ip) ilock(ip); }
    if (!ip) { leave(); return -1; }
    if (ip->type != T_FILE) { iunlockput(ip); leave(); return -1; }
    if (flags & XFS_TRUNC) itrunc(ip);
    f->ip = ip;
    f->flags = flags;
    f->offset = (flags & XFS_APPEND) ? ip->size : 0;
    iunlock(ip);
    leave();
    return 0;
}
int xfs_read(xfs_file *f, void *data, size_t size)
{
    if (!f || !f->ip || !(f->flags & XFS_READ) || (!data && size) || size > INT_MAX) return -1;
    enter();
    ilock(f->ip);
    int n = readi(f->ip, 0, (uintptr_t)data, f->offset, size);
    if (n > 0) f->offset += n;
    iunlock(f->ip);
    leave();
    return n;
}
int xfs_write(xfs_file *f, const void *data, size_t size)
{
    if (!f || !f->ip || !(f->flags & XFS_WRITE) || (!data && size) || size > INT_MAX) return -1;
    size_t total = 0;
    while (total < size) {
        // Bound each transaction (including bitmap, indirect and inode blocks).
        size_t chunk = size - total;
        if (chunk > 2 * BSIZE) chunk = 2 * BSIZE;
        enter();
        ilock(f->ip);
        if (f->flags & XFS_APPEND) f->offset = f->ip->size;
        int n = writei(f->ip, 0, (uintptr_t)((const uchar *)data + total), f->offset, chunk);
        if (n > 0) f->offset += n;
        iunlock(f->ip);
        leave();
        if (n <= 0) return total ? (int)total : -1;
        total += n;
        if ((size_t)n != chunk) break;
    }
    return total;
}
void xfs_close(xfs_file *f)
{
    if (!f || !f->ip) return;
    enter();
    iput(f->ip);
    *f = (xfs_file){0};
    leave();
}
int xfs_stat(const char *path, struct xv6_stat *st)
{
    if (!mounted || !st || !valid_path(path)) return -1;
    enter();
    struct inode *ip = namei((char *)path);
    if (ip) { ilock(ip); stati(ip, st); iunlockput(ip); }
    leave();
    return ip ? 0 : -1;
}
int xfs_mkdir(const char *path)
{
    if (!mounted || !valid_path(path)) return -1;
    enter();
    struct inode *ip = create(path, T_DIR);
    if (ip) iunlockput(ip);
    leave();
    return ip ? 0 : -1;
}
int xfs_list(const char *path, xfs_dir_cb cb, void *arg)
{
    if (!mounted || !valid_path(path) || !cb) return -1;
    enter();
    struct inode *ip = namei((char *)path);
    if (!ip) { leave(); return -1; }
    ilock(ip);
    int result = -1;
    if (ip->type == T_DIR) {
        result = 0;
        for (uint off = 0; off < ip->size; off += sizeof(struct xv6_dirent)) {
            struct xv6_dirent de;
            if (readi(ip, 0, (uintptr_t)&de, off, sizeof(de)) != sizeof(de)) { result = -1; break; }
            if (!de.inum) continue;
            char name[DIRSIZ + 1];
            memcpy(name, de.name, DIRSIZ); name[DIRSIZ] = 0;
            if (cb(name, de.inum, arg)) break;
        }
    }
    iunlockput(ip);
    leave();
    return result;
}
int xfs_unlink(const char *path)
{
    if (!mounted || !valid_path(path)) return -1;
    enter();
    char name[DIRSIZ];
    uint off;
    struct inode *dp = nameiparent((char *)path, name), *ip = NULL;
    if (!dp) { leave(); return -1; }
    ilock(dp);
    if (!namecmp(name, ".") || !namecmp(name, "..")) goto fail;
    ip = dirlookup(dp, name, &off);
    if (!ip) goto fail;
    ilock(ip);
    if (ip->type == T_DIR) {
        for (uint at = 2 * sizeof(struct xv6_dirent); at < ip->size; at += sizeof(struct xv6_dirent)) {
            struct xv6_dirent entry;
            if (readi(ip, 0, (uintptr_t)&entry, at, sizeof(entry)) != sizeof(entry) || entry.inum) goto locked_fail;
        }
    }
    struct xv6_dirent empty = {0};
    if (writei(dp, 0, (uintptr_t)&empty, off, sizeof(empty)) != sizeof(empty)) goto locked_fail;
    if (ip->type == T_DIR) { dp->nlink--; iupdate(dp); }
    iunlockput(dp);
    ip->nlink--;
    iupdate(ip);
    iunlockput(ip);
    leave();
    return 0;
locked_fail:
    iunlockput(ip);
fail:
    iunlockput(dp);
    leave();
    return -1;
}
int xfs_link(const char *oldpath, const char *newpath)
{
    if (!mounted || !valid_path(oldpath) || !valid_path(newpath)) return -1;
    enter();
    struct inode *ip = namei((char *)oldpath);
    if (!ip) { leave(); return -1; }
    ilock(ip);
    if (ip->type != T_FILE) { iunlockput(ip); leave(); return -1; }
    ip->nlink++; iupdate(ip); iunlock(ip);
    char name[DIRSIZ];
    struct inode *dp = nameiparent((char *)newpath, name);
    int ok = 0;
    if (dp) {
        ilock(dp);
        ok = !dirlink(dp, name, ip->inum);
        iunlockput(dp);
    }
    if (!ok) { ilock(ip); ip->nlink--; iupdate(ip); iunlock(ip); }
    iput(ip);
    leave();
    return ok ? 0 : -1;
}

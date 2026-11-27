#pragma once
#include "xv6_port.h"

enum { XFS_READ = 1, XFS_WRITE = 2, XFS_CREATE = 4, XFS_TRUNC = 8, XFS_APPEND = 16 };
typedef struct { struct inode *ip; uint offset; unsigned flags; } xfs_file;
typedef int (*xfs_dir_cb)(const char *name, uint inum, void *arg);
int xfs_mount(const void *image, size_t size);
int xfs_open(xfs_file *, const char *path, unsigned flags);
int xfs_read(xfs_file *, void *data, size_t size);
int xfs_write(xfs_file *, const void *data, size_t size);
void xfs_close(xfs_file *);
int xfs_stat(const char *path, struct xv6_stat *);
int xfs_mkdir(const char *path);
int xfs_unlink(const char *path);
int xfs_link(const char *oldpath, const char *newpath);
// Callback runs under filesystem lock: it must NOT call another xfs API.
int xfs_list(const char *path, xfs_dir_cb cb, void *arg);
int xfs_selftest(void);

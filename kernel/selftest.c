#include "xfs.h"

// Exercises the same code on the board and in the host sanitizer test.
// Reserved names only; refuse to modify any pre-existing test directory.
int xfs_selftest(void)
{
    xfs_file f = {0}, held = {0};
    struct xv6_stat st;
    const char *stage = "create test directory";
    if (xfs_mkdir("/.xv6test")) {
        puts("selftest: /.xv6test already exists or disk is full; refusing to overwrite");
        return -1;
    }
#define CHECK(test, label) do { stage = label; if (!(test)) goto fail; } while (0)
    CHECK(!xfs_open(&f, "/.xv6test/data", XFS_WRITE | XFS_CREATE), "create file");
    uchar written[257], readback[257];
    // Cross block boundaries and the 12-direct-block / single-indirect boundary.
    for (unsigned i = 0; i < 64; ++i) {
        for (unsigned j = 0; j < sizeof(written); ++j) written[j] = (uchar)(i * 17 + j);
        CHECK(xfs_write(&f, written, sizeof(written)) == sizeof(written), "indirect write");
    }
    xfs_close(&f);
    CHECK(!xfs_open(&f, "/.xv6test/data", XFS_READ), "reopen");
    for (unsigned i = 0; i < 64; ++i) {
        for (unsigned j = 0; j < sizeof(written); ++j) written[j] = (uchar)(i * 17 + j);
        CHECK(xfs_read(&f, readback, sizeof(readback)) == sizeof(readback) &&
              !memcmp(written, readback, sizeof(written)), "read data verification");
    }
    CHECK(xfs_read(&f, readback, 1) == 0, "EOF");
    xfs_close(&f);
    CHECK(!xfs_link("/.xv6test/data", "/.xv6test/link"), "hard link");
    CHECK(!xfs_stat("/.xv6test/link", &st) && st.nlink == 2, "link count");
    CHECK(!xfs_open(&held, "/.xv6test/link", XFS_READ), "hold open inode");
    CHECK(xfs_unlink("/.xv6test") == -1, "reject nonempty directory removal");
    CHECK(!xfs_unlink("/.xv6test/data") && !xfs_unlink("/.xv6test/link"), "unlink paths");
    CHECK(xfs_read(&held, readback, 1) == 1 && readback[0] == 0, "unlinked open file survives");
    xfs_close(&held);
    CHECK(!xfs_open(&f, "/.xv6test/append", XFS_WRITE | XFS_CREATE), "append create");
    CHECK(xfs_write(&f, "a", 1) == 1, "append initial write");
    xfs_close(&f);
    CHECK(!xfs_open(&f, "/.xv6test/append", XFS_WRITE | XFS_APPEND), "append open");
    CHECK(xfs_write(&f, "b", 1) == 1, "append write");
    xfs_close(&f);
    CHECK(!xfs_open(&f, "/.xv6test/append", XFS_READ), "append read open");
    CHECK(xfs_read(&f, readback, 2) == 2 && !memcmp(readback, "ab", 2), "append content");
    xfs_close(&f);
    CHECK(!xfs_open(&f, "/.xv6test/append", XFS_WRITE | XFS_TRUNC), "truncate");
    xfs_close(&f);
    CHECK(!xfs_stat("/.xv6test/append", &st) && st.size == 0, "truncate size");
    CHECK(!xfs_unlink("/.xv6test/append") && !xfs_unlink("/.xv6test"), "cleanup");
    CHECK(xfs_open(&f, "/123456789012345", XFS_WRITE | XFS_CREATE) == -1, "reject long filename");
    puts("selftest: PASS (direct/indirect IO, links, unlink-open, append, truncate, directories)");
    return 0;
fail:
    xfs_close(&f);
    xfs_close(&held);
    printf("selftest: FAIL at %s (test files retained for inspection)\n", stage);
    return -1;
#undef CHECK
}

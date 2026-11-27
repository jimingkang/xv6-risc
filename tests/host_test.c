#include "xfs.h"
#include "shell_parse.h"
#include <assert.h>
#include <stdlib.h>

static void *writer(void *arg)
{
    char path[32];
    snprintf(path, sizeof(path), "/thread%u", (unsigned)(uintptr_t)arg);
    for (int i = 0; i < 12; ++i) {
        xfs_file f;
        assert(!xfs_open(&f, path, XFS_WRITE | XFS_CREATE | XFS_APPEND));
        assert(xfs_write(&f, "parallel\n", 9) == 9);
        xfs_close(&f);
    }
    return NULL;
}
static void parser_test(void)
{
    char input[] = "write /test 'hello world' \"a b\" escaped\\ word ''";
    char *argv[8];
    assert(shell_split(input, argv, 8) == 6);
    assert(!strcmp(argv[2], "hello world"));
    assert(!strcmp(argv[3], "a b"));
    assert(!strcmp(argv[4], "escaped word"));
    assert(!strcmp(argv[5], ""));
    char bad[] = "cat 'unterminated";
    assert(shell_split(bad, argv, 8) == -1);
    char many[] = "a b c";
    assert(shell_split(many, argv, 2) == -1);
    char path[128];
    assert(!shell_path("/a/b", "../../c/./d/..", path, sizeof(path)) && !strcmp(path, "/c"));
    assert(!shell_path("/", "../../../", path, sizeof(path)) && !strcmp(path, "/"));
    assert(!shell_path("/a", "/absolute", path, sizeof(path)) && !strcmp(path, "/absolute"));
    assert(shell_path("/", "123456789012345", path, sizeof(path)) == -1);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    assert(!fseek(file, 0, SEEK_END));
    long size = ftell(file);
    assert(size > 0 && !fseek(file, 0, SEEK_SET));
    void *image = malloc(size);
    assert(image && fread(image, 1, size, file) == (size_t)size);
    fclose(file);
    assert(!xfs_mount(image, size));
    free(image);
    xfs_file f;
    char data[32];
    assert(!xfs_open(&f, "/README", XFS_READ));
    assert(xfs_read(&f, data, 9) == 9);
    xfs_close(&f);
    if (argc > 2 && !strcmp(argv[2], "replay")) {
        assert(!memcmp(data, "RECOVERED", 9));
        struct superblock *sb = (void *)((uchar *)xv6_disk_data() + BSIZE);
        assert(*(int *)((uchar *)xv6_disk_data() + sb->logstart * BSIZE) == 0);
        puts("log recovery: PASS");
        return 0;
    }
    assert(!memcmp(data, "esp-xv6: ", 9));
    parser_test();
    for (int i = 0; i < 3; ++i) assert(!xfs_selftest());
    pthread_t threads[4];
    for (uintptr_t i = 0; i < 4; ++i) assert(!pthread_create(&threads[i], NULL, writer, (void *)i));
    for (unsigned i = 0; i < 4; ++i) {
        assert(!pthread_join(threads[i], NULL));
        char path[32];
        snprintf(path, sizeof(path), "/thread%u", i);
        struct xv6_stat st;
        assert(!xfs_stat(path, &st) && st.size == 12 * 9);
        assert(!xfs_unlink(path));
    }
    puts("concurrent filesystem API: PASS");
    assert(!xfs_open(&f, "/full", XFS_WRITE | XFS_CREATE));
    char block[BSIZE]; memset(block, 'x', sizeof(block));
    unsigned written = 0;
    for (unsigned i = 0; i < 256; ++i) {
        int n = xfs_write(&f, block, sizeof(block));
        if (n <= 0) break;
        written += n;
    }
    assert(written > NDIRECT * BSIZE && written < 256 * BSIZE);
    xfs_close(&f);
    assert(!xfs_unlink("/full"));
    assert(!xfs_selftest());
    puts("out-of-space / reclaim / parser: PASS");
    return 0;
}

#include "userproc.h"
#include "xfs.h"
#include <assert.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *image = fopen(argv[1], "rb"); assert(image);
    fseek(image, 0, SEEK_END); long size = ftell(image); rewind(image);
    unsigned char *disk = malloc(size); assert(disk);
    assert(fread(disk, 1, size, image) == (size_t)size); fclose(image);
    assert(!xfs_mount(disk, size)); free(disk);
    const char *paths[] = {"/bin/hello", "/bin/forktest", "/bin/execdemo", "/bin/fault"};
    for (unsigned i = 0; i < 4; ++i) {
        struct xv6_stat st;
        assert(!xfs_stat(paths[i], &st) && st.size < 32768 && st.size > sizeof(u_elf_header));
        unsigned char *bytes = malloc(st.size); assert(bytes);
        xfs_file f;
        assert(!xfs_open(&f, paths[i], XFS_READ));
        assert(xfs_read(&f, bytes, st.size) == (int)st.size); xfs_close(&f);
        u_elf_header h; u_elf_phdr ph[4]; u_elf_layout layout;
        memcpy(&h, bytes, sizeof(h)); assert(h.phnum <= 4);
        memcpy(ph, bytes + h.phoff, h.phnum * sizeof(*ph));
        assert(!xv6_user_elf_check(&h, ph, st.size, &layout));
        uint32_t note[6]; memcpy(note, bytes + layout.note.offset, sizeof(note));
        assert(!xv6_user_abi_check(note)); free(bytes);
    }
    xfs_file f; char fixture[10];
    assert(!xfs_open(&f, "/forkdata", XFS_READ));
    assert(xfs_read(&f, fixture, sizeof(fixture)) == 10 && !memcmp(fixture, "0123456789", 10));
    xfs_close(&f);
    assert(!xfs_selftest());
    puts("PACKAGED USER FILESYSTEM PASSED (96KiB image + real xv6 reads + ELF checks)");
    return 0;
}

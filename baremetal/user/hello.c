#include "user.h"
static volatile int zero_bss;
int main(int argc, char **argv)
{
    if (zero_bss != 0 || argc < 1 || !argv[0] || argv[argc]) return 91;
    if (u_write(1, (void *)0x3ffb0000, 4) != -1) return 92;
    zero_bss = 1234; // the next exec must clear this again
    if (argc > 1 && u_streq(argv[1], "from-fork")) {
        char inherited[2];
        if (u_read(3, inherited, 2) != 2 || inherited[0] != '4' || inherited[1] != '5') return 93;
    }
    int fd = u_open("/userio", U_READ | U_WRITE | U_CREATE | U_TRUNC);
    if (fd < 3 || u_write(fd, "USER", 4) != 4 || u_close(fd)) return 94;
    fd = u_open("/userio", U_READ);
    char readback[4];
    if (fd < 3 || u_read(fd, readback, 4) != 4 || readback[0] != 'U' ||
        readback[1] != 'S' || readback[2] != 'E' || readback[3] != 'R' || u_close(fd)) return 95;
    u_puts("USER hello pid="); u_number(u_getpid());
    u_puts(" ppid="); u_number(u_getppid());
    u_puts(" argc="); u_number(argc); u_puts("\n");
    for (int i=0;i<argc;++i) { u_puts("argv: ");u_puts(argv[i]);u_puts("\n"); }
    u_sleep(2);
    u_puts("USER hello: PASS (argv, fresh BSS, syscall pointer bounds, file IO)\n");
    return argc > 1 && (u_streq(argv[1],"from-fork") || u_streq(argv[1],"replaced")) ? 23 : 0;
}

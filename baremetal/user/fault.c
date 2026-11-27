#include "user.h"
int main(int argc,char **argv)
{
    (void)argc;(void)argv;
    u_puts("USER fault: intentional illegal instruction\n");
    __asm__ volatile("ill");
    return 96;
}

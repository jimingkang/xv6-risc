#include "user.h"
int main(int argc,char **argv)
{
    (void)argc;(void)argv;
    int pid=u_getpid();
    char *args[]={"hello","replaced",0};
    if(u_exec("/missing",args)!=-1 || u_exec("/README",args)!=-1 || u_getpid()!=pid)return 94;
    u_puts("USER exec pid="); u_number(pid);
    u_puts(": failed loads preserved process; replacing image\n");
    u_exec("/bin/hello",args);
    return 95;
}

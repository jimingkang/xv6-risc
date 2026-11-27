#include "user.h"
static volatile int global_value=7;
int main(int argc,char **argv)
{
    (void)argc;(void)argv;
    volatile int local=11;
    volatile int *pointer=&local;
    volatile int *global_pointer=&global_value;
    char copy[8]="parent";
    int fd=u_open("/forkdata",U_READ);
    char bytes[2];
    if(fd<3 || u_read(fd,bytes,2)!=2 || bytes[0]!='0' || bytes[1]!='1')return 81;
    int parent=u_getpid();
    int child=u_fork();
    if(child<0)return 82;
    if(child==0){
        if(u_getpid()==parent || u_getppid()!=parent || *pointer!=11 || *global_pointer!=7)return 83;
        *pointer=22;*global_pointer=99;copy[0]='c';
        for(volatile unsigned k=0;k<400000;++k){}
        if(*pointer!=22 || *global_pointer!=99 || copy[0]!='c')return 84;
        if(u_read(fd,bytes,2)!=2 || bytes[0]!='2' || bytes[1]!='3')return 85;
        // Both slots are occupied: bounded fork must fail without damaging either process.
        if(u_fork()!=-1)return 86;
        char *args[]={"hello","from-fork",0};
        u_exec("/bin/hello",args);
        return 87; // successful exec must not return
    }
    for(volatile unsigned k=0;k<400000;++k){}
    if(*pointer!=11 || *global_pointer!=7 || copy[0]!='p')return 88;
    int status=-1;
    if(u_wait(&status)!=child || status!=23)return 89;
    if(u_read(fd,bytes,2)!=2 || bytes[0]!='6' || bytes[1]!='7')return 90;
    if(u_close(fd) || u_wait(&status)!=-1)return 91;
    u_puts("USER fork: PASS (parent/child returns, pointer identity, private stack/data, shared FD offset across exec, wait=23)\n");
    return 0;
}

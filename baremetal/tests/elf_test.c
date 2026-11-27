#include "userproc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *f = fopen(argv[1], "rb"); assert(f);
    fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
    unsigned char *bytes = malloc(size); assert(bytes);
    assert(fread(bytes, 1, size, f) == (size_t)size); fclose(f);
    u_elf_header valid = *(u_elf_header *)bytes, h;
    u_elf_phdr original[4], ph[4];
    assert(valid.phnum <= 4 && valid.phoff + valid.phnum * sizeof(*ph) <= (unsigned long)size);
    memcpy(original, bytes + valid.phoff, valid.phnum * sizeof(*ph));
    u_elf_layout out;
    assert(!xv6_user_elf_check(&valid, original, size, &out));
    uint32_t note[6]; memcpy(note, bytes + out.note.offset, sizeof(note));
    assert(!xv6_user_abi_check(note)); note[5] = 1; assert(xv6_user_abi_check(note) == -1);
#define REJECT(change) do { h=valid;memcpy(ph,original,sizeof(ph));change;assert(xv6_user_elf_check(&h,ph,size,&out)==-1); } while(0)
    REJECT(h.ident[4]=2);
    REJECT(h.ident[5]=2);
    REJECT(h.machine=243);
    REJECT(h.type=3);
    REJECT(h.phnum=5);
    REJECT(h.phoff=0xfffffff0u);
    REJECT(h.entry=U_BASE);
    REJECT(h.entry=U_CODE+U_CODE_SIZE);
    REJECT(ph[0].memsz=U_CODE_SIZE+1);
    REJECT(ph[0].filesz=ph[0].memsz+1);
    REJECT(ph[0].offset=0xffffffffu);
    REJECT(ph[0].flags=7);
    REJECT(ph[1].vaddr=0x3ffb0000u);
    REJECT(ph[1].memsz=U_DATA_SIZE+1);
    REJECT(ph[1].align=3);
    REJECT(ph[2].type=0);
    REJECT(ph[2].filesz=25);
    free(bytes);
    puts("USER ELF VALIDATION PASSED (actual ELF + malformed boundaries, ASan/UBSan)");
    return 0;
}

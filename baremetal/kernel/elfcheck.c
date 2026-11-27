#include "userproc.h"
#include <string.h>

_Static_assert(sizeof(u_elf_header) == 52, "ELF32 header");
_Static_assert(sizeof(u_elf_phdr) == 32, "ELF32 phdr");
static int inside(uint32_t start, uint32_t len, uint32_t base, uint32_t size)
{ return start >= base && start - base <= size && len <= size - (start - base); }

int xv6_user_abi_check(const uint32_t note[6])
{
    const uint32_t expected[6] = {4, 8, 1, 0x00365658, 1, 0};
    return memcmp(note, expected, sizeof(expected)) ? -1 : 0;
}

int xv6_user_elf_check(const u_elf_header *h, const u_elf_phdr *ph,
                       uint32_t size, u_elf_layout *out)
{
    if (memcmp(h->ident, "\177ELF", 4) || h->ident[4] != 1 || h->ident[5] != 1 ||
        h->ident[6] != 1 || h->type != 2 || h->machine != 94 || h->version != 1 ||
        h->ehsize != sizeof(*h) || h->phentsize != sizeof(*ph) ||
        !h->phnum || h->phnum > 4 || h->phoff < sizeof(*h) ||
        !inside(h->phoff, h->phnum * sizeof(*ph), 0, size)) return -1;
    int code = 0, data = 0, note = 0;
    memset(out, 0, sizeof(*out));
    for (unsigned i = 0; i < h->phnum; ++i) {
        const u_elf_phdr *p = &ph[i];
        if (!inside(p->offset, p->filesz, 0, size)) return -1;
        if (p->type == 4) {
            if (note++ || p->filesz != 24) return -1;
            out->note = *p;
        } else if (p->type == 1) {
            if (p->filesz > p->memsz || !p->memsz ||
                (p->align && ((p->align & (p->align - 1)) || p->align > 4096 ||
                (p->offset % p->align != p->vaddr % p->align)))) return -1;
            if (p->flags == 5 && p->vaddr == U_CODE &&
                inside(p->vaddr, p->memsz, U_CODE, U_CODE_SIZE)) {
                if (code++ || !p->filesz) return -1;
                out->code = *p;
            } else if (p->flags == 6 && p->vaddr == U_BASE &&
                       inside(p->vaddr, p->memsz, U_BASE, U_DATA_SIZE)) {
                if (data++) return -1;
                out->data = *p;
            } else return -1;
        } else if (p->type != 0) return -1;
    }
    if (code != 1 || data != 1 || note != 1 ||
        !inside(h->entry, 3, U_CODE, out->code.filesz) || (h->entry & 3)) return -1;
    out->entry = h->entry;
    return 0;
}

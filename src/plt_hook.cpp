#include "log.h"
#include "plt_hook.h"
#include <link.h>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <elf.h>
#include <sys/mman.h>
#include <unistd.h>

struct Ctx {
    const char* lib;
    const char* sym;
    void* repl;
    void** first_slot;
    void* first_orig;
    int patched;
    bool found;
};

static bool write_ptr(void** slot, void* val) {
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t a = (uintptr_t)slot;
    void* ps = (void*)(a & ~(uintptr_t)(page - 1));
    if (mprotect(ps, (size_t)page, PROT_READ | PROT_WRITE) != 0) {
        mod_log("mprotect 失败 errno=%d", errno);
        return false;
    }
    *slot = val;
    __builtin___clear_cache((char*)slot, (char*)slot + sizeof(void*));
    return true;
}

int patch_got(const char* lib, const char* sym, void* repl, void** first_orig) {
    Ctx c{lib, sym, repl, nullptr, nullptr, 0, false};
    dl_iterate_phdr([](struct dl_phdr_info* info, size_t, void* data) -> int {
        auto* c = (Ctx*)data;
        if (!info->dlpi_name) return 0;
        const char* b = strrchr(info->dlpi_name, '/');
        const char* nm = b ? b + 1 : info->dlpi_name;
        if (strcmp(nm, c->lib) != 0) return 0;

        const ElfW(Addr) bias = info->dlpi_addr;
        const ElfW(Dyn)* dyn = nullptr;
        for (int i = 0; i < info->dlpi_phnum; i++)
            if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
                dyn = (const ElfW(Dyn)*)(bias + info->dlpi_phdr[i].p_vaddr);
        if (!dyn) return 0;

        const ElfW(Sym)* symtab = nullptr;
        const char* strtab = nullptr;
        const ElfW(Rela)* rela = nullptr;
        size_t relasz = 0;
        for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; d++) {
            switch (d->d_tag) {
                case DT_SYMTAB: symtab = (const ElfW(Sym)*)(bias + d->d_un.d_ptr); break;
                case DT_STRTAB: strtab = (const char*)(bias + d->d_un.d_ptr); break;
                case DT_JMPREL: rela = (const ElfW(Rela)*)(bias + d->d_un.d_ptr); break;
                case DT_PLTRELSZ: relasz = d->d_un.d_val; break;
            }
        }
        if (!symtab || !strtab || !rela || !relasz) return 0;

        for (size_t i = 0; i < relasz / sizeof(ElfW(Rela)); i++) {
            uint32_t si = ELF64_R_SYM(rela[i].r_info);
            const char* sn = strtab + symtab[si].st_name;
            if (strcmp(sn, c->sym) != 0) continue;
            void** slot = (void**)(bias + rela[i].r_offset);
            if (!c->found) {
                c->found = true;
                c->first_orig = *slot;

            }
            if (write_ptr(slot, c->repl)) c->patched++;
        }
        return 0;
    }, &c);
    if (first_orig) *first_orig = c.first_orig;
    mod_log("patch %s/%s: 命中 %d 处", lib, sym, c.patched);
    return c.patched;
}


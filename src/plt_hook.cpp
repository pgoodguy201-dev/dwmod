// 无 Dobby 的 GOT/PLT hook：改写目标库的重定位表条目
#include "log.h"
#include <link.h>
#include <cstring>
#include <cerrno>
#include <cstdint>
#include <elf.h>
#include <android/log.h>
#include <sys/mman.h>
#include <unistd.h>

struct GotTarget {
    void** slot = nullptr;
    void* original = nullptr;
};

static GotTarget g_eglSwap;

// 在指定库里找符号 name 的 GOT 槽位
static bool find_got(const char* libname, const char* symname, GotTarget& out) {
    struct Ctx {
        const char* lib;
        const char* sym;
        GotTarget* res;
        bool done;
    } ctx{libname, symname, &out, false};

    dl_iterate_phdr([](struct dl_phdr_info* info, size_t, void* data) -> int {
        auto* c = (Ctx*)data;
        if (!info->dlpi_name) return 0;
        const char* base = strrchr(info->dlpi_name, '/');
        const char* nm = base ? base + 1 : info->dlpi_name;
        if (strcmp(nm, c->lib) != 0) return 0;

        const ElfW(Addr) bias = info->dlpi_addr;
        const ElfW(Dyn)* dyn = nullptr;
        for (int i = 0; i < info->dlpi_phnum; i++) {
            if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
                dyn = (const ElfW(Dyn)*)(bias + info->dlpi_phdr[i].p_vaddr);
            }
        }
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

        size_t n = relasz / sizeof(ElfW(Rela));
        for (size_t i = 0; i < n; i++) {
            uint32_t symidx = ELF64_R_SYM(rela[i].r_info);
            const char* sn = strtab + symtab[symidx].st_name;
            if (strcmp(sn, c->sym) == 0) {
                void** slot = (void**)(bias + rela[i].r_offset);
                c->res->slot = slot;
                c->res->original = *slot;
                c->done = true;
                return 1;
            }
        }
        return 0;
    }, &ctx);
    return ctx.done;
}

bool hook_egl_swap(void* replacement) {
    if (g_eglSwap.slot) { *g_eglSwap.slot = replacement; return true; }
    if (!find_got("libunity.so", "eglSwapBuffers", g_eglSwap)) {
        mod_log("GOT 里找不到 eglSwapBuffers（libunity）");
        return false;
    }
    mod_log("eglSwapBuffers GOT slot=%p 原函数=%p", (void*)g_eglSwap.slot, g_eglSwap.original);
    // GOT 在 RELRO 段是只读的，先放开写权限
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t addr = (uintptr_t)g_eglSwap.slot;
    void* page_start = (void*)(addr & ~(uintptr_t)(page - 1));
    if (mprotect(page_start, (size_t)page, PROT_READ | PROT_WRITE) != 0) {
        mod_log("mprotect 失败 errno=%d", errno);
        return false;
    }
    *g_eglSwap.slot = replacement;
    __builtin___clear_cache((char*)g_eglSwap.slot, (char*)g_eglSwap.slot + sizeof(void*));
    mod_log("GOT 写入完成，新函数=%p", (void*)replacement);
    return true;
}

void* orig_egl_swap() { return g_eglSwap.original; }

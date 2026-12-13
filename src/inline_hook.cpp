#include "log.h"
#include <cstring>
#include <cstdint>
#include <sys/mman.h>
#include <unistd.h>
#include <dlfcn.h>
#include <cstdio>

// ARM64 跳板：LDR X16,#8 ; BR X16 ; .quad target
static const uint32_t kLdrX16 = 0x58000050u;
static const uint32_t kBrX16  = 0xd61f0200u;

static bool insn_relocatable(uint32_t insn) {
    // ADRP / B / BL / LDR(literal) 这几类复制后地址会错，拒绝
    if ((insn & 0x9F000000u) == 0x90000000u) return false;
    if ((insn & 0x7C000000u) == 0x14000000u) return false;
    if ((insn & 0xFF000000u) == 0x58000000u) return false;
    return true;
}

static void* alloc_rwx(size_t n) {
    void* p = mmap(nullptr, n, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return (p == MAP_FAILED) ? nullptr : p;
}

bool inline_hook(void* target, void* repl, void** trampoline_out) {
    if (!target || !repl) return false;
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t t = (uintptr_t)target;

    // 检查前 4 条指令能否安全搬移
    uint32_t* ins = (uint32_t*)target;
    for (int i = 0; i < 4; i++) {
        if (!insn_relocatable(ins[i])) {
            mod_log("inline_hook: 第%d条指令不可搬移 (%08x)", i, ins[i]);
            return false;
        }
    }

    void* tramp = alloc_rwx(64);
    if (!tramp) { mod_log("inline_hook: 分配跳板失败"); return false; }

    uint32_t* tr = (uint32_t*)tramp;
    // 原 4 条指令
    for (int i = 0; i < 4; i++) tr[i] = ins[i];
    // 跳回 target+16
    tr[4] = kLdrX16;
    tr[5] = kBrX16;
    *(uint64_t*)&tr[6] = (uint64_t)(t + 16);

    // 让目标页可写
    void* ps = (void*)(t & ~(uintptr_t)(page - 1));
    if (mprotect(ps, (size_t)page, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        mod_log("inline_hook: mprotect 失败");
        munmap(tramp, 64);
        return false;
    }

    // 写跳转
    uint32_t* tp = (uint32_t*)t;
    tp[0] = kLdrX16;
    tp[1] = kBrX16;
    *(uint64_t*)&tp[2] = (uint64_t)repl;
    __builtin___clear_cache((char*)t, (char*)t + 16);

    if (trampoline_out) *trampoline_out = tramp;
    mod_log("inline_hook 成功 target=%p repl=%p tramp=%p", target, repl, tramp);
    return true;
}

// 读 maps 判断用了哪个图形 API
void detect_graphics_api() {
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) { mod_log("读 maps 失败"); return; }
    char line[512];
    bool vulkan = false, gles = false;
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "libvulkan")) vulkan = true;
        if (strstr(line, "libGLESv")) gles = true;
    }
    fclose(f);
    mod_log("图形API检测: vulkan=%d gles=%d", vulkan, gles);
}

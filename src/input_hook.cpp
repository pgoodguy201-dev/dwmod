#include "log.h"
#include "imgui.h"
#include <jni.h>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <dlfcn.h>

extern bool inline_hook(void* target, void* repl, void** trampoline_out);

struct Range { uintptr_t start, end, off; char perms[8]; char path[256]; };

static bool find_lib(const char* name, uintptr_t* base, uintptr_t* data_lo, uintptr_t* data_hi) {
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return false;
    char line[512];
    bool got = false;
    while (fgets(line, sizeof line, f)) {
        unsigned long s, e, o;
        char perms[8], path[256] = {0};
        if (sscanf(line, "%lx-%lx %7s %lx %*s %*s %255s", &s, &e, perms, &o, path) < 4) continue;
        const char* b = strrchr(path, '/');
        const char* nm = b ? b + 1 : path;
        if (strcmp(nm, name) != 0) continue;
        if (!got) { *base = s - o; got = true; }
        if (perms[0] == 'r' && perms[1] == 'w') {
            if (*data_lo == 0 || s < *data_lo) *data_lo = s;
            if (e > *data_hi) *data_hi = e;
        }
    }
    fclose(f);
    return got;
}

static bool readable(const char* p) {
    if (!p) return false;
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return false;
    char line[512];
    bool ok = false;
    uintptr_t a = (uintptr_t)p;
    while (fgets(line, sizeof line, f)) {
        unsigned long s, e;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &s, &e, perms) < 3) continue;
        if (a >= s && a < e) { ok = perms[0] == 'r'; break; }
    }
    fclose(f);
    return ok;
}

static void* g_orig_inject = nullptr;
static jmethodID m_action = nullptr, m_x = nullptr, m_y = nullptr, m_pc = nullptr;
extern bool g_menu_visible;
static bool g_3f_started = false;
static bool g_im_ready = false;

static jboolean hook_inject(JNIEnv* env, jobject thiz, jobject event) {
    if (event && !m_action) {
        jclass c = env->GetObjectClass(event);
        m_action = env->GetMethodID(c, "getAction", "()I");
        m_x = env->GetMethodID(c, "getX", "()F");
        m_y = env->GetMethodID(c, "getY", "()F");
        m_pc = env->GetMethodID(c, "getPointerCount", "()I");
    }
    if (event && m_action) {
        int act = env->CallIntMethod(event, m_action);
        int pc = m_pc ? env->CallIntMethod(event, m_pc) : 1;
        // 三指按下 = 切换菜单显示
        if (pc >= 3) {
            if (!g_3f_started) {
                g_3f_started = true;
                g_menu_visible = !g_menu_visible;
                mod_log("三指切换菜单 -> %d", (int)g_menu_visible);
            }
        } else if ((act & 0xff) == 1) {
            g_3f_started = false;
        }
        float x = env->CallFloatMethod(event, m_x);
        float y = env->CallFloatMethod(event, m_y);
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        int a = act & 0xff;
        if (a == 0) io.AddMouseButtonEvent(0, true);
        else if (a == 1 || a == 3) io.AddMouseButtonEvent(0, false);
        if (act == 0) mod_log("触摸 DOWN %.1f,%.1f", x, y);
    }
    using Fn = jboolean (*)(JNIEnv*, jobject, jobject);
    return g_orig_inject ? ((Fn)g_orig_inject)(env, thiz, event) : JNI_FALSE;
}

void start_input_hook() {
    uintptr_t base = 0, dlo = 0, dhi = 0;
    if (!find_lib("libunity.so", &base, &dlo, &dhi)) {
        mod_log("input: 找不到 libunity");
        return;
    }
    mod_log("input: libunity base=%p data=%p-%p", (void*)base, (void*)dlo, (void*)dhi);

    // 1) 在可读段里找字符串 "nativeInjectEvent"
    const char* needle = "nativeInjectEvent";
    size_t nlen = strlen(needle);
    uintptr_t str_addr = 0;
    for (uintptr_t a = base; a < dhi; a += 8) {
        if (memcmp((void*)a, needle, nlen) == 0 && ((char*)a)[nlen] == '\0') { str_addr = a; break; }
    }
    if (!str_addr) { mod_log("input: 找不到 nativeInjectEvent 字符串"); return; }
    mod_log("input: 字符串地址 %p", (void*)str_addr);

    // 2) 在数据段找指向它的指针（JNINativeMethod.name）
    void* fn = nullptr;
    for (uintptr_t a = dlo; a + 24 <= dhi; a += 8) {
        if (*(uintptr_t*)a != str_addr) continue;
        const char* sig = *(const char**) (a + 8);
        void* f = *(void**)(a + 16);
        if (!readable(sig) || !f) continue;
        if (strstr(sig, "MotionEvent") == nullptr) continue;
        mod_log("input: 命中表项 name=%p sig=%s fn=%p", (void*)a, sig, f);
        fn = f;
        break;
    }
    if (!fn) { mod_log("input: 没找到 nativeInjectEvent 表项"); return; }

    void* tramp = nullptr;
    if (inline_hook(fn, (void*)hook_inject, &tramp)) {
        g_orig_inject = tramp;
        mod_log("input: nativeInjectEvent hook 成功 tramp=%p", tramp);
    } else {
        mod_log("input: inline hook 失败");
    }
}

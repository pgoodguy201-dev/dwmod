#include "log.h"
#include "imgui.h"
#include <jni.h>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <dlfcn.h>
#include <vector>

extern bool inline_hook(void* target, void* repl, void** trampoline_out);

struct Seg { uintptr_t start, end; bool rw; };

static bool collect_segs(const char* name, std::vector<Seg>& segs, uintptr_t* base) {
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
        if (perms[0] != 'r') continue;
        segs.push_back({s, e, perms[1] == 'w'});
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

static jclass g_cMotion = nullptr, g_cKey = nullptr;
static jmethodID m_keyCode = nullptr, m_keyAction = nullptr;

static jboolean hook_inject(JNIEnv* env, jobject thiz, jobject event) {
    if (!g_cMotion) {
        jclass mc = env->FindClass("android/view/MotionEvent");
        jclass kc = env->FindClass("android/view/KeyEvent");
        g_cMotion = (jclass)env->NewGlobalRef(mc);
        g_cKey = (jclass)env->NewGlobalRef(kc);
    }

    if (event && g_cMotion && env->IsInstanceOf(event, g_cMotion)) {
        if (!m_action) {
            jclass c = env->GetObjectClass(event);
            m_action = env->GetMethodID(c, "getAction", "()I");
            m_x = env->GetMethodID(c, "getX", "()F");
            m_y = env->GetMethodID(c, "getY", "()F");
            m_pc = env->GetMethodID(c, "getPointerCount", "()I");
        }
        int act = env->CallIntMethod(event, m_action);
        int pc = m_pc ? env->CallIntMethod(event, m_pc) : 1;
        float x = env->CallFloatMethod(event, m_x);
        float y = env->CallFloatMethod(event, m_y);
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        int a = act & 0xff;
        if (a == 0) io.AddMouseButtonEvent(0, true);
        else if (a == 1 || a == 3) io.AddMouseButtonEvent(0, false);
        // 三指也算备用
        if (pc >= 3) {
            if (!g_3f_started) { g_3f_started = true; g_menu_visible = !g_menu_visible; mod_log("三指切换 -> %d", (int)g_menu_visible); }
        } else if (a == 1) g_3f_started = false;
    } else if (event && g_cKey && env->IsInstanceOf(event, g_cKey)) {
        if (!m_keyCode) {
            jclass c = env->GetObjectClass(event);
            m_keyCode = env->GetMethodID(c, "getKeyCode", "()I");
            m_keyAction = env->GetMethodID(c, "getAction", "()I");
        }
        int code = env->CallIntMethod(event, m_keyCode);
        int kact = env->CallIntMethod(event, m_keyAction);
        if (kact == 0 && (code == 24 || code == 25)) {   // 24=音量+, 25=音量-
            g_menu_visible = !g_menu_visible;
            mod_log("音量键(%d)切换菜单 -> %d", code, (int)g_menu_visible);
        }
    }

    using Fn = jboolean (*)(JNIEnv*, jobject, jobject);
    return g_orig_inject ? ((Fn)g_orig_inject)(env, thiz, event) : JNI_FALSE;
}

void start_input_hook() {
    std::vector<Seg> segs;
    uintptr_t base = 0;
    if (!collect_segs("libunity.so", segs, &base)) { mod_log("input: 找不到 libunity"); return; }
    mod_log("input: libunity base=%p，可读段 %zu 个", (void*)base, segs.size());

    const char* needle = "nativeInjectEvent";
    size_t nlen = strlen(needle);
    uintptr_t str_addr = 0;
    for (auto& sg : segs) {
        for (uintptr_t a = sg.start; a + nlen < sg.end; a++) {
            if (*(char*)a != 'n') continue;
            if (memcmp((void*)a, needle, nlen) == 0 && ((char*)a)[nlen] == '\0') { str_addr = a; break; }
        }
        if (str_addr) break;
    }
    if (!str_addr) { mod_log("input: 找不到 nativeInjectEvent 字符串"); return; }
    mod_log("input: 字符串地址 %p", (void*)str_addr);

    void* fn = nullptr;
    for (auto& sg : segs) {
        if (!sg.rw) continue;
        for (uintptr_t a = sg.start; a + 24 <= sg.end; a += 8) {
            if (*(uintptr_t*)a != str_addr) continue;
            const char* sig = *(const char**)(a + 8);
            void* f = *(void**)(a + 16);
            if (!sig || !f) continue;
            if (strstr(sig, "MotionEvent") == nullptr) continue;
            mod_log("input: 命中 name=%p sig=%s fn=%p", (void*)a, sig, f);
            fn = f;
            break;
        }
        if (fn) break;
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

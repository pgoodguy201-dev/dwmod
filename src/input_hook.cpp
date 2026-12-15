#include "log.h"
#include "imgui.h"
#include <jni.h>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <dlfcn.h>
#include <vector>
#include <mutex>

struct TouchEv { int type; float x, y; }; // 0=pos 1=down 2=up
static std::mutex g_touch_mtx;
static std::vector<TouchEv> g_touch_q;
static void touch_push(int type, float x, float y) {
    std::lock_guard<std::mutex> lk(g_touch_mtx);
    if (g_touch_q.size() < 256) g_touch_q.push_back({type, x, y});
}
void flush_touch_events() {
    std::vector<TouchEv> q;
    { std::lock_guard<std::mutex> lk(g_touch_mtx); q.swap(g_touch_q); }
    if (q.empty()) return;
    if (!ImGui::GetCurrentContext()) return;
    ImGuiIO& io = ImGui::GetIO();
    for (auto& e : q) {
        if (e.type == 0) io.AddMousePosEvent(e.x, e.y);
        else if (e.type == 1) io.AddMouseButtonEvent(0, true);
        else if (e.type == 2) io.AddMouseButtonEvent(0, false);
    }
}

extern bool inline_hook(void* target, void* repl, void** trampoline_out);

struct Seg { uintptr_t start, end; bool rw; bool exec; };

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
        segs.push_back({s, e, perms[1] == 'w', perms[2] == 'x'});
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

// Java 层注入入口：com.dwmod.Touch.feed(MotionEvent)
extern "C" JNIEXPORT void JNICALL
Java_com_dwmod_Touch_feed(JNIEnv* env, jclass, jobject event) {
    if (!event) return;
    static int calls = 0;
    if (calls < 5) mod_log("Java feed 触发 #%d", calls);
    calls++;
    static jmethodID mAction = nullptr, mX = nullptr, mY = nullptr, mPc = nullptr;
    if (!mAction) {
        jclass c = env->GetObjectClass(event);
        mAction = env->GetMethodID(c, "getAction", "()I");
        mX = env->GetMethodID(c, "getX", "()F");
        mY = env->GetMethodID(c, "getY", "()F");
        mPc = env->GetMethodID(c, "getPointerCount", "()I");
        if (!ImGui::GetCurrentContext()) mod_log("input: ImGui 未初始化，事件丢弃");
    }

    int act = env->CallIntMethod(event, mAction);
    int pc = mPc ? env->CallIntMethod(event, mPc) : 1;
    float x = env->CallFloatMethod(event, mX);
    float y = env->CallFloatMethod(event, mY);

    touch_push(0, x, y);
    int a = act & 0xff;
    if (a == 0) touch_push(1, x, y);
    else if (a == 1 || a == 3) touch_push(2, x, y);

    static bool logged = false;
    if (!logged && a == 0) { logged = true; mod_log("触摸事件到达: %.1f,%.1f pc=%d", x, y, pc); }
}

void start_input_hook() {
    mod_log("input: 由 Java 层 Touch.feed 驱动");
}

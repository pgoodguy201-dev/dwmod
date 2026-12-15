#include "log.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cstring>
#include <mutex>
#include <vector>
#include <pthread.h>
#include "plt_hook.h"
#include <dlfcn.h>
#include <cstring>
#include <mutex>
#include <vector>

extern void draw_menu();
extern void draw_fab();
extern void flush_touch_events();

static EGLBoolean (*g_orig_swap)(EGLDisplay, EGLSurface) = nullptr;
static __eglMustCastToProperFunctionPointerType (*g_orig_getproc)(const char*) = nullptr;
static int g_swap_calls = 0;

static bool g_imgui_ready = false;
bool g_menu_visible = true;
static pthread_mutex_t g_render_lock = PTHREAD_MUTEX_INITIALIZER;

static void init_imgui(int w, int h) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2((float)w, (float)h);
    io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.ConfigInputTrickleEventQueue = false;

    const char* fonts[] = {
        "/system/fonts/SysSans-Hans-Regular.ttf",
        "/system/fonts/SysFont-Hans-Regular.ttf",
        "/system/fonts/NotoSansCJK-Regular.ttc",
        "/system/fonts/DroidSansFallback.ttf",
    };
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = false;
    bool loaded = false;
    for (auto f : fonts) {
        if (io.Fonts->AddFontFromFileTTF(f, 34.0f, &cfg, io.Fonts->GetGlyphRangesChineseSimplifiedCommon())) {
            mod_log("字体: %s", f); loaded = true; break;
        }
        io.Fonts->Clear();
    }
    if (!loaded) {
        mod_log("中文字体加载失败，用默认字体");
        io.Fonts->AddFontDefault();
    }
    ImGui_ImplOpenGL3_Init("#version 300 es");
    g_imgui_ready = true;
    mod_log("ImGui 就绪 %dx%d", w, h);
}

static EGLBoolean my_swap(EGLDisplay, EGLSurface);
static void* my_getproc(const char* name) {
    if (name) {
        if (strcmp(name, "eglSwapBuffers") == 0 || strcmp(name, "eglSwapBuffersWithDamageKHR") == 0) {
            mod_log("getproc 拦截 %s -> 返回我们的实现", name);
            return (void*)my_swap;
        }
    }
    return g_orig_getproc ? (void*)g_orig_getproc(name) : nullptr;
}

static EGLBoolean my_swap(EGLDisplay dpy, EGLSurface surf) {
    if (g_swap_calls < 3) mod_log("my_swap 被调用 #%d dpy=%p surf=%p", g_swap_calls, (void*)dpy, (void*)surf);
    g_swap_calls++;
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (w <= 0 || h <= 0) return g_orig_swap ? g_orig_swap(dpy, surf) : EGL_TRUE;

    pthread_mutex_lock(&g_render_lock);
    if (!g_imgui_ready) init_imgui(w, h);
    if (g_imgui_ready) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)w, (float)h);
        ImGui_ImplOpenGL3_NewFrame();
        flush_touch_events();
        ImGui::NewFrame();
        {
            static int dbg = 0;
            if (dbg < 12) {
                ImGuiIO& io2 = ImGui::GetIO();
                mod_log("frame%d mouse=%.1f,%.1f down=%d", dbg, io2.MousePos.x, io2.MousePos.y, (int)io2.MouseDown[0]);
                dbg++;
            }
        }
        draw_fab();
        if (g_menu_visible) draw_menu();
        ImGui::Render();
        glViewport(0, 0, w, h);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
    pthread_mutex_unlock(&g_render_lock);
    return g_orig_swap ? g_orig_swap(dpy, surf) : EGL_TRUE;
}

bool inline_hook(void* target, void* repl, void** trampoline_out);
void detect_graphics_api();

void start_input_hook();

void start_render() {
    detect_graphics_api();
    bool swap_ok = false, proc_ok = false;
    for (int i = 0; i < 300 && !(swap_ok && proc_ok); i++) {
        if (!swap_ok) swap_ok = patch_got("libunity.so", "eglSwapBuffers", (void*)my_swap, (void**)&g_orig_swap) > 0;
        if (!proc_ok) proc_ok = patch_got("libunity.so", "eglGetProcAddress", (void*)my_getproc, (void**)&g_orig_getproc) > 0;
        if (swap_ok && proc_ok) break;
        struct timespec ts{0, 200 * 1000 * 1000};
        nanosleep(&ts, nullptr);
    }
    mod_log("GOT hook: swap=%d getproc=%d", swap_ok, proc_ok);

    // 最后手段：inline hook libEGL 里的函数本体
    for (int i = 0; i < 150; i++) {
        void* h = dlopen("libEGL.so", RTLD_NOW);
        if (h) {
            void* fn = dlsym(h, "eglSwapBuffers");
            if (fn) {
                void* tramp = nullptr;
                if (inline_hook(fn, (void*)my_swap, &tramp)) {
                    g_orig_swap = (EGLBoolean(*)(EGLDisplay, EGLSurface))tramp;
                    mod_log("libEGL eglSwapBuffers inline hook 成功，原函数跳板=%p", tramp);
                    start_input_hook();
                    return;
                }
                mod_log("inline hook 失败，函数地址=%p", fn);
                return;
            }
        }
        struct timespec ts{0, 200 * 1000 * 1000};
        nanosleep(&ts, nullptr);
    }
    mod_log("libEGL 一直没加载");
}

#include "log.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cstring>
#include <pthread.h>

extern void draw_menu();
bool hook_egl_swap(void* replacement);
void* orig_egl_swap();

static bool g_imgui_ready = false;
static EGLBoolean (*g_orig_swap)(EGLDisplay, EGLSurface) = nullptr;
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

    const char* fonts[] = {
        "/system/fonts/NotoSansCJK-Regular.ttc",
        "/system/fonts/DroidSansFallback.ttf",
        "/system/fonts/NotoSansSC-Regular.otf",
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

static int g_swap_calls = 0;

static EGLBoolean my_swap(EGLDisplay dpy, EGLSurface surf) {
    if (g_swap_calls < 3) mod_log("my_swap 被调用 #%d dpy=%p surf=%p", g_swap_calls, (void*)dpy, (void*)surf);
    g_swap_calls++;
    if (!g_orig_swap) g_orig_swap = (EGLBoolean(*)(EGLDisplay, EGLSurface))orig_egl_swap();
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
        ImGui::NewFrame();
        draw_menu();
        ImGui::Render();
        glViewport(0, 0, w, h);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
    pthread_mutex_unlock(&g_render_lock);
    return g_orig_swap ? g_orig_swap(dpy, surf) : EGL_TRUE;
}

void start_render() {
    // 等一会儿再装 hook，确保 libunity 已把重定位做完
    for (int i = 0; i < 300; i++) {
        if (hook_egl_swap((void*)my_swap)) {
            mod_log("eglSwapBuffers hook 已安装");
            return;
        }
        struct timespec ts{0, 200 * 1000 * 1000};
        nanosleep(&ts, nullptr);
    }
    mod_log("hook 安装失败");
}

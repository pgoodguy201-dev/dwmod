#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <initializer_list>
#include <android/log.h>
#include <sys/stat.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE* g_fp = nullptr;

void mod_log(const char* fmt, ...) {
    pthread_mutex_lock(&g_lock);
    if (!g_fp) {
        const char* dirs[] = {
            "/storage/emulated/0/Android/data/com.smillingsnaillstudios.dummywar/files",
            "/sdcard/Android/data/com.smillingsnaillstudios.dummywar/files",
        };
        for (auto d : dirs) {
            mkdir("/storage/emulated/0/Android/data/com.smillingsnaillstudios.dummywar", 0777);
            mkdir(d, 0777);
            char path[320];
            snprintf(path, sizeof path, "%s/dwmod.log", d);
            g_fp = fopen(path, "a");
            if (g_fp) break;
        }
    }
    char buf[512];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "DWMod", "%s", buf);
    if (g_fp) { fprintf(g_fp, "%s\n", buf); fflush(g_fp); }
    pthread_mutex_unlock(&g_lock);
}
#include "il2cpp_api.h"
// dbg 定义在 il2cpp_api.h 之前，LOGI/LOGE 仅用于 bind()

static void* libil2cpp = nullptr;

static bool wait_il2cpp(int sec = 60) {
    for (int i = 0; i < sec * 10; i++) {
        libil2cpp = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_NOW);
        if (libil2cpp) { mod_log("libil2cpp 已加载 (等待 %d ms)", i * 100); return true; }
        usleep(100 * 1000);
    }
    return false;
}

static Il2CppImage* find_image(const char* want) {
    size_t n = 0;
    auto dom = ic::domain_get();
    if (!dom) return nullptr;
    auto asms = ic::domain_get_assemblies(dom, &n);
    mod_log("assemblies 数量 = %zu", n);
    for (size_t i = 0; i < n; i++) {
        auto img = ic::assembly_get_image(asms[i]);
        if (!img) continue;
        const char* nm = ic::image_get_name(img);
        if (nm && strcmp(nm, want) == 0) {
            mod_log("找到 image: %s", nm);
            return img;
        }
    }
    return nullptr;
}

static void dump_class(Il2CppImage* img, const char* ns, const char* name) {
    auto k = ic::class_from_name(img, ns, name);
    if (!k) { mod_log("找不到类 %s.%s", ns, name); return; }
    mod_log("=== %s.%s ===", ns, name);
    int fc = 0;
    void* iter = nullptr;
    FieldInfo* fi;
    while ((fi = ic::class_get_fields(k, &iter)) != nullptr) {
        const char* fn = ic::field_get_name(fi);
        if (!fn) break;
        size_t off = ic::field_get_offset(fi);
        auto ty = ic::field_get_type(fi);
        char* tn = ty ? ic::type_get_name(ty) : nullptr;
        mod_log("  field %-28s offset=0x%zx type=%s", fn, off, tn ? tn : "?");
        if (tn) ic::il2cpp_free(tn);
        if (++fc > 60) break;
    }
    mod_log("  字段数=%d", fc);
    for (const char* m : {"get_DamageStat","get_RateStat","get_RangeStat","get_AccuracyStat","get_MobilityStat","get_Interval"}) {
        auto mi = ic::class_get_method_from_name(k, m, 0);
        if (mi) {
            auto rt = ic::method_get_return_type(mi);
            char* rn = rt ? ic::type_get_name(rt) : nullptr;
            mod_log("  method %-22s 返回 %s", m, rn ? rn : "?");
            if (rn) ic::il2cpp_free(rn);
        }
    }
}

static void* worker(void*) {
    mod_log("worker 启动");
    if (!wait_il2cpp()) { mod_log("等不到 libil2cpp"); return nullptr; }
    mod_log("开始绑定 il2cpp API");
    if (!ic::bind()) { mod_log("bind 失败"); return nullptr; }
    mod_log("bind 成功");

    // 等到 il2cpp 完全初始化后再碰 API（早期调用 domain_get 会挂死）
    mod_log("等待 il2cpp 初始化 25s ...");
    sleep(25);
    mod_log("开始探测 domain");
    void* dom = ic::domain_get();
    mod_log("domain = %p", dom);
    if (!dom) { mod_log("domain 为空，放弃"); return nullptr; }

    size_t n = 0;
    mod_log("查询 assemblies ...");
    auto asms = ic::domain_get_assemblies((Il2CppDomain*)dom, &n);
    mod_log("assemblies 返回 %p, 数量 %zu", (void*)asms, n);
    if (!asms || n == 0) return nullptr;

    Il2CppImage* img = nullptr;
    for (size_t i = 0; i < n; i++) {
        auto im = ic::assembly_get_image(asms[i]);
        const char* nm = im ? ic::image_get_name(im) : nullptr;
        if (i < 5) mod_log("  image[%zu] = %s", i, nm ? nm : "(null)");
        if (nm && (strcmp(nm, "Assembly-CSharp") == 0 || strcmp(nm, "Assembly-CSharp.dll") == 0)) { img = im; break; }
    }
    mod_log("image = %p", (void*)img);
    if (!img) { mod_log("没找到 Assembly-CSharp"); return nullptr; }

    dump_class(img, "CombatSandbox.Demo", "WeaponDef");
    dump_class(img, "CombatSandbox", "ArenaTarget");
    dump_class(img, "CombatSandbox", "CombatBrain");
    dump_class(img, "CombatSandbox", "CarriedRifle");
    dump_class(img, "CombatSandbox", "Physiology");
    mod_log("PROBE DONE");
    return nullptr;
}

extern "C" __attribute__((constructor)) void on_load() {
    mod_log("libdwmod.so 已注入");
    pthread_t t;
    pthread_create(&t, nullptr, worker, nullptr);
}

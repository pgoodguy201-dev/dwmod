#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <cstring>
#include <initializer_list>
#include "il2cpp_api.h"

static void* libil2cpp = nullptr;

static bool wait_il2cpp(int sec = 60) {
    for (int i = 0; i < sec * 10; i++) {
        libil2cpp = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_NOW);
        if (libil2cpp) { LOGI("libil2cpp 已加载 (等待 %d ms)", i * 100); return true; }
        usleep(100 * 1000);
    }
    return false;
}

static Il2CppImage* find_image(const char* want) {
    size_t n = 0;
    auto dom = ic::domain_get();
    if (!dom) return nullptr;
    auto asms = ic::domain_get_assemblies(dom, &n);
    LOGI("assemblies 数量 = %zu", n);
    for (size_t i = 0; i < n; i++) {
        auto img = ic::assembly_get_image(asms[i]);
        if (!img) continue;
        const char* nm = ic::image_get_name(img);
        if (nm && strcmp(nm, want) == 0) {
            LOGI("找到 image: %s", nm);
            return img;
        }
    }
    return nullptr;
}

static void dump_class(Il2CppImage* img, const char* ns, const char* name) {
    auto k = ic::class_from_name(img, ns, name);
    if (!k) { LOGE("找不到类 %s.%s", ns, name); return; }
    LOGI("=== %s.%s ===", ns, name);
    int fc = 0;
    void* iter = nullptr;
    FieldInfo* fi;
    while ((fi = ic::class_get_fields(k, &iter)) != nullptr) {
        const char* fn = ic::field_get_name(fi);
        if (!fn) break;
        size_t off = ic::field_get_offset(fi);
        auto ty = ic::field_get_type(fi);
        char* tn = ty ? ic::type_get_name(ty) : nullptr;
        LOGI("  field %-28s offset=0x%zx type=%s", fn, off, tn ? tn : "?");
        if (tn) ic::il2cpp_free(tn);
        if (++fc > 60) break;
    }
    LOGI("  字段数=%d", fc);
    for (const char* m : {"get_DamageStat","get_RateStat","get_RangeStat","get_AccuracyStat","get_MobilityStat","get_Interval"}) {
        auto mi = ic::class_get_method_from_name(k, m, 0);
        if (mi) {
            auto rt = ic::method_get_return_type(mi);
            char* rn = rt ? ic::type_get_name(rt) : nullptr;
            LOGI("  method %-22s 返回 %s", m, rn ? rn : "?");
            if (rn) ic::il2cpp_free(rn);
        }
    }
}

static void* worker(void*) {
    if (!wait_il2cpp()) { LOGE("等不到 libil2cpp"); return nullptr; }
    if (!ic::bind()) return nullptr;
    for (int i = 0; i < 100 && !ic::domain_get(); i++) usleep(100 * 1000);
    auto dom = ic::domain_get();
    if (!dom) { LOGE("domain 为空"); return nullptr; }
    ic::thread_attach(dom);
    auto img = find_image("Assembly-CSharp");
    if (!img) { LOGE("没找到 Assembly-CSharp"); return nullptr; }
    dump_class(img, "CombatSandbox.Demo", "WeaponDef");
    dump_class(img, "CombatSandbox", "ArenaTarget");
    dump_class(img, "CombatSandbox", "CombatBrain");
    LOGI("PROBE DONE");
    return nullptr;
}

extern "C" __attribute__((constructor)) static void on_load() {
    LOGI("libdwmod.so 已注入");
    pthread_t t;
    pthread_create(&t, nullptr, worker, nullptr);
}

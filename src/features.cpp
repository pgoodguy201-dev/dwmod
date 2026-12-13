#include "log.h"
#include "il2cpp_api.h"
#include <vector>
#include <cstring>
#include <cstdio>

// 菜单可调状态
float g_wep_damage = 1.0f;
int   g_wep_mag    = -1;
float g_wep_rpm    = 1.0f;
float g_wep_recoil = 1.0f;
bool  g_apply_now  = false;

static Il2CppImage* g_img = nullptr;
static std::vector<void*> g_weapons;
static void* g_ctor_ptr = nullptr;
static void (*g_ctor_orig)(void*) = nullptr;
static Il2CppClass* g_wep_class = nullptr;

// 按名字找类（忽略命名空间）
Il2CppClass* find_class_ns(Il2CppImage* img, const char* name) {
    size_t n = ic::image_get_class_count(img);
    for (size_t i = 0; i < n; i++) {
        auto k = ic::image_get_class(img, i);
        if (!k) continue;
        const char* nm = ic::class_get_name(k);
        if (nm && strcmp(nm, name) == 0) return k;
    }
    return nullptr;
}

FieldInfo* find_field(Il2CppClass* k, const char* name) {
    void* it = nullptr;
    FieldInfo* f;
    while ((f = ic::class_get_fields(k, &it))) {
        const char* n = ic::field_get_name(f);
        if (n && strcmp(n, name) == 0) return f;
    }
    return nullptr;
}

static void* method_ptr(const MethodInfo* mi) {
    if (!mi) return nullptr;
    return *(void**)((const char*)mi + 32);
}

static void hook_ctor(void* self) {
    if (self && g_weapons.size() < 2000) g_weapons.push_back(self);
    if (g_ctor_orig) g_ctor_orig(self);
}

void features_init(Il2CppImage* img) {
    g_img = img;
    // 枚举诊断：找出武器/单位相关的真实类名
    size_t n = ic::image_get_class_count(img);
    int shown = 0;
    for (size_t i = 0; i < n && shown < 80; i++) {
        auto k = ic::image_get_class(img, i);
        if (!k) continue;
        const char* nm = ic::class_get_name(k);
        const char* ns = ic::class_get_namespace(k);
        if (!nm) continue;
        if (strstr(nm, "Weapon") || strstr(nm, "Rifle") || strstr(nm, "Ballistic") ||
            strstr(nm, "Brain") || strstr(nm, "Soldier") || strstr(nm, "Unit") ||
            strstr(nm, "Player") || strstr(nm, "Motor") || strstr(nm, "Catalog")) {
            mod_log("  class %s.%s", ns ? ns : "", nm);
            shown++;
        }
    }
    mod_log("枚举到 %d 个相关类", shown);

    g_wep_class = find_class_ns(img, "WeaponDef");
    if (!g_wep_class) { mod_log("找不到 WeaponDef"); return; }

    // 打印 WeaponCatalog 的静态字段
    auto cat = find_class_ns(img, "WeaponCatalog");
    if (cat) {
        void* it = nullptr;
        FieldInfo* f;
        while ((f = ic::class_get_fields(cat, &it))) {
            const char* n = ic::field_get_name(f);
            size_t off = ic::field_get_offset(f);
            if (n) mod_log("  WeaponCatalog field %s off=%zu%s", n, off, off == 0 ? " (static)" : "");
        }
    }

    // 先从 WeaponCatalog.All 静态字段读武器列表
    if (cat) {
        FieldInfo* fAll = find_field(cat, "All");
        if (fAll) {
            void* list = nullptr;
            ic::field_static_get_value(fAll, &list);
            mod_log("WeaponCatalog.All = %p", list);
            if (list) {
                uintptr_t v10 = *(uintptr_t*)((char*)list + 0x10);
                uintptr_t v18 = *(uintptr_t*)((char*)list + 0x18);
                uintptr_t v20 = *(uintptr_t*)((char*)list + 0x20);
                mod_log("All 布局: +10=%p +18=%llu +20=%p", (void*)v10,
                        (unsigned long long)v18, (void*)v20);
                // 情况 A：数组本身（元素从 +0x20 开始，长度在 +0x18）
                if (v18 > 0 && v18 < 5000) {
                    for (unsigned i = 0; i < v18; i++) {
                        void* w = *(void**)((char*)list + 0x20 + i * 8);
                        if (w) g_weapons.push_back(w);
                    }
                    mod_log("按数组解析，得到 %zu 个武器", g_weapons.size());
                }
                // 情况 B：List<T>（_items@0x10）
                if (g_weapons.empty() && v10) {
                    void* items = (void*)v10;
                    int len = *(int*)((char*)items + 0x18);
                    if (len > 0 && len < 5000) {
                        for (int i = 0; i < len; i++) {
                            void* w = *(void**)((char*)items + 0x20 + i * 8);
                            if (w) g_weapons.push_back(w);
                        }
                        mod_log("按 List 解析，得到 %zu 个武器", g_weapons.size());
                    }
                }
            }
        }
    }

    // 记录 WeaponDef 构造出来的实例
    void* it = nullptr;
    const MethodInfo* mi;
    while ((mi = ic::class_get_methods(g_wep_class, &it))) {
        const char* mn = ic::method_get_name(mi);
        if (mn && strcmp(mn, ".ctor") == 0) {
            void* p = method_ptr(mi);
            if (p) {
                void* tramp = nullptr;
                extern bool inline_hook(void*, void*, void**);
                if (inline_hook(p, (void*)hook_ctor, &tramp)) {
                    g_ctor_orig = (void(*)(void*))tramp;
                    g_ctor_ptr = p;
                    mod_log("WeaponDef.ctor hooked ok");
                }
            }
            break;
        }
    }
    mod_log("features_init 完成，已记录武器实例 %zu", g_weapons.size());
}

// 应用武器修改
void features_apply() {
    if (g_weapons.empty() || !g_wep_class) { mod_log("没有武器实例"); return; }
    int n = 0;
    for (void* w : g_weapons) {
        if (g_wep_damage != 1.0f) {
            // 伤害走 MuzzleVelocity/BulletMass/Drag 组合，直接放大初速
            float* mv = (float*)((char*)w + 0x3c);
            *mv *= g_wep_damage;
        }
        if (g_wep_mag > 0) {
            *(int*)((char*)w + 0x50) = g_wep_mag;
        }
        if (g_wep_rpm != 1.0f) {
            float* r = (float*)((char*)w + 0x48);
            *r *= g_wep_rpm;
        }
        if (g_wep_recoil != 1.0f) {
            float* rc = (float*)((char*)w + 0x58);
            *rc *= g_wep_recoil;
        }
        n++;
    }
    mod_log("应用武器修改到 %d 个实例 (dmg=%.2f mag=%d rpm=%.2f rec=%.2f)", n, g_wep_damage, g_wep_mag, g_wep_rpm, g_wep_recoil);
}

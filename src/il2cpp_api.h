#pragma once
#include <dlfcn.h>
#include <cstddef>
#include <cstdint>
#include <android/log.h>

extern void mod_log(const char* fmt, ...);
#define LOGI(...) mod_log(__VA_ARGS__)
#define LOGE(...) mod_log(__VA_ARGS__)

// 只声明用到的 il2cpp 导出 API（libil2cpp.so 里 2659 个导出中确认存在）
struct Il2CppImage;
struct Il2CppAssembly;
struct Il2CppClass;
struct Il2CppDomain;
struct MethodInfo;
struct FieldInfo;

namespace ic {
using domain_get_t              = Il2CppDomain* (*)();
using domain_get_assemblies_t   = const Il2CppAssembly** (*)(Il2CppDomain*, size_t*);
using assembly_get_image_t      = Il2CppImage* (*)(const Il2CppAssembly*);
using image_get_name_t          = const char* (*)(const Il2CppImage*);
using class_from_name_t         = Il2CppClass* (*)(const Il2CppImage*, const char*, const char*);
using class_get_name_t          = const char* (*)(Il2CppClass*);
using class_get_namespace_t     = const char* (*)(Il2CppClass*);
using class_get_method_from_name_t = MethodInfo* (*)(Il2CppClass*, const char*, int);
using method_get_name_t         = const char* (*)(const MethodInfo*);
using method_get_param_count_t  = int (*)(const MethodInfo*);
using class_get_fields_t        = FieldInfo* (*)(Il2CppClass*, void**);
using field_get_name_t          = const char* (*)(FieldInfo*);
using field_get_offset_t        = size_t (*)(FieldInfo*);
using field_get_type_t          = void* (*)(FieldInfo*);
using thread_attach_t           = void* (*)(Il2CppDomain*);
using class_get_parent_t        = Il2CppClass* (*)(Il2CppClass*);
using method_get_return_type_t  = void* (*)(const MethodInfo*);
using type_get_name_t           = char* (*)(const void*);
using il2cpp_free_t             = void (*)(void*);
using image_get_class_count_t   = size_t (*)(const Il2CppImage*);
using image_get_class_t         = Il2CppClass* (*)(const Il2CppImage*, size_t);
using field_get_value_t         = void (*)(void*, FieldInfo*, void*);
using field_set_value_t         = void (*)(void*, FieldInfo*, void*);
using field_static_get_value_t  = void (*)(FieldInfo*, void*);
using class_get_methods_t       = const MethodInfo* (*)(Il2CppClass*, void**);
using object_get_class_t        = Il2CppClass* (*)(void*);

inline domain_get_t domain_get;
inline domain_get_assemblies_t domain_get_assemblies;
inline assembly_get_image_t assembly_get_image;
inline image_get_name_t image_get_name;
inline class_from_name_t class_from_name;
inline class_get_name_t class_get_name;
inline class_get_namespace_t class_get_namespace;
inline class_get_method_from_name_t class_get_method_from_name;
inline method_get_name_t method_get_name;
inline method_get_param_count_t method_get_param_count;
inline class_get_fields_t class_get_fields;
inline field_get_name_t field_get_name;
inline field_get_offset_t field_get_offset;
inline field_get_type_t field_get_type;
inline thread_attach_t thread_attach;
inline class_get_parent_t class_get_parent;
inline method_get_return_type_t method_get_return_type;
inline type_get_name_t type_get_name;
inline il2cpp_free_t il2cpp_free;
inline image_get_class_count_t image_get_class_count;
inline image_get_class_t image_get_class;
inline field_get_value_t field_get_value;
inline field_set_value_t field_set_value;
inline field_static_get_value_t field_static_get_value;
inline class_get_methods_t class_get_methods;
inline object_get_class_t object_get_class;

inline bool bind() {
    void* h = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_NOW);
    if (!h) h = dlopen("libil2cpp.so", RTLD_NOW);
    if (!h) { LOGE("libil2cpp.so 未加载"); return false; }
#define B(v, n) v = (v##_t)dlsym(h, n); if (!v) { LOGE("缺失符号 %s", n); return false; }
    B(domain_get, "il2cpp_domain_get");
    B(domain_get_assemblies, "il2cpp_domain_get_assemblies");
    B(assembly_get_image, "il2cpp_assembly_get_image");
    B(image_get_name, "il2cpp_image_get_name");
    B(class_from_name, "il2cpp_class_from_name");
    B(class_get_name, "il2cpp_class_get_name");
    B(class_get_namespace, "il2cpp_class_get_namespace");
    B(class_get_method_from_name, "il2cpp_class_get_method_from_name");
    B(method_get_name, "il2cpp_method_get_name");
    B(method_get_param_count, "il2cpp_method_get_param_count");
    B(class_get_fields, "il2cpp_class_get_fields");
    B(field_get_name, "il2cpp_field_get_name");
    B(field_get_offset, "il2cpp_field_get_offset");
    B(field_get_type, "il2cpp_field_get_type");
    B(thread_attach, "il2cpp_thread_attach");
    B(class_get_parent, "il2cpp_class_get_parent");
    B(method_get_return_type, "il2cpp_method_get_return_type");
    B(type_get_name, "il2cpp_type_get_name");
    B(il2cpp_free, "il2cpp_free");
    B(image_get_class_count, "il2cpp_image_get_class_count");
    B(image_get_class, "il2cpp_image_get_class");
    B(field_get_value, "il2cpp_field_get_value");
    B(field_set_value, "il2cpp_field_set_value");
    B(field_static_get_value, "il2cpp_field_static_get_value");
    B(class_get_methods, "il2cpp_class_get_methods");
    B(object_get_class, "il2cpp_object_get_class");
#undef B
    LOGI("il2cpp API 绑定完成");
    return true;
}
} // namespace ic

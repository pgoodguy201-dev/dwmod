#include "log.h"
#include <cstdio>
#include <pthread.h>
#include <sys/stat.h>
#include <android/log.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE* g_fp = nullptr;

void mod_log(const char* fmt, ...) {
    pthread_mutex_lock(&g_lock);
    if (!g_fp) {
        const char* pkg = "/storage/emulated/0/Android/data/com.smillingsnaillstudios.dummywar";
        mkdir(pkg, 0777);
        char path[320];
        snprintf(path, sizeof path, "%s/files", pkg);
        mkdir(path, 0777);
        snprintf(path, sizeof path, "%s/files/dwmod.log", pkg);
        g_fp = fopen(path, "a");
    }
    char buf[1024];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "DWMod", "%s", buf);
    if (g_fp) { fprintf(g_fp, "%s\n", buf); fflush(g_fp); }
    pthread_mutex_unlock(&g_lock);
}

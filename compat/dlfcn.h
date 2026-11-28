#pragma once
#include <windows.h>

#define RTLD_LAZY   1
#define RTLD_NOW    2
#define RTLD_GLOBAL 0
#define RTLD_LOCAL  0

static inline void *dlopen(const char *file, int mode) {
    (void)mode;
    return file ? (void *)LoadLibraryA(file) : (void *)GetModuleHandleA(NULL);
}
static inline void *dlsym(void *handle, const char *name) {
    return (void *)GetProcAddress((HMODULE)handle, name);
}
static inline int dlclose(void *handle) {
    return FreeLibrary((HMODULE)handle) ? 0 : -1;
}
static inline const char *dlerror(void) { return "dlopen error"; }

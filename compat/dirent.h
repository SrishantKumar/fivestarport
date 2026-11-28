#pragma once
#ifndef PG_WIN_DIRENT_H
#define PG_WIN_DIRENT_H

#include <windows.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

struct dirent {
    uint64_t d_ino;
    unsigned char d_type;
    char d_name[MAX_PATH];
};

typedef struct {
    HANDLE handle;
    WIN32_FIND_DATAA data;
    int first;
    struct dirent ent;
} DIR;

static inline DIR *opendir(const char *name) {
    if (!name || !*name) return NULL;
    size_t len = strlen(name);
    char *pattern = (char *)malloc(len + 4);
    if (!pattern) return NULL;
    strcpy(pattern, name);
    if (pattern[len - 1] != '/' && pattern[len - 1] != '\\') {
        strcat(pattern, "\\*");
    } else {
        strcat(pattern, "*");
    }
    DIR *d = (DIR *)calloc(1, sizeof(DIR));
    if (!d) { free(pattern); return NULL; }
    d->handle = FindFirstFileA(pattern, &d->data);
    free(pattern);
    if (d->handle == INVALID_HANDLE_VALUE) {
        free(d);
        return NULL;
    }
    d->first = 1;
    return d;
}

static inline struct dirent *readdir(DIR *dirp) {
    if (!dirp) return NULL;
    if (dirp->first) {
        dirp->first = 0;
    } else {
        if (!FindNextFileA(dirp->handle, &dirp->data)) return NULL;
    }
    dirp->ent.d_type = (dirp->data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? DT_DIR : DT_REG;
    strncpy(dirp->ent.d_name, dirp->data.cFileName, MAX_PATH - 1);
    dirp->ent.d_name[MAX_PATH - 1] = '\0';
    return &dirp->ent;
}

static inline int closedir(DIR *dirp) {
    if (!dirp) return -1;
    if (dirp->handle != INVALID_HANDLE_VALUE) FindClose(dirp->handle);
    free(dirp);
    return 0;
}

static inline DIR *fdopendir(int fd) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    char path[MAX_PATH];
    DWORD len = GetFinalPathNameByHandleA(h, path, MAX_PATH, FILE_NAME_NORMALIZED);
    if (len == 0 || len >= MAX_PATH) return NULL;
    return opendir(path);
}

#ifdef __cplusplus
}
#endif
#endif // PG_WIN_DIRENT_H

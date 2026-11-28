#pragma once
#include <sys/stat.h>

#define FTS_PHYSICAL 0x0010
#define FTS_NOCHDIR  0x0004
#define FTS_F        8
#define FTS_D        1

typedef struct _ftsent {
    unsigned short fts_info;
    char *fts_path;
    char *fts_name;
    struct stat *fts_statp;
} FTSENT;

typedef struct { int dummy; } FTS;

static inline FTS *fts_open(char *const *path_argv, int options, int (*compar)(const FTSENT **, const FTSENT **)) {
    (void)path_argv; (void)options; (void)compar;
    return NULL;
}
static inline FTSENT *fts_read(FTS *ftsp) { (void)ftsp; return NULL; }
static inline int fts_close(FTS *ftsp) { (void)ftsp; return 0; }

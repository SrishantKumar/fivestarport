#pragma once
#ifndef PG_WIN_MACHO_DYLD_H
#define PG_WIN_MACHO_DYLD_H

#include <stdint.h>

static inline uint32_t _dyld_image_count(void) { return 0; }
static inline const char *_dyld_get_image_name(uint32_t image_index) { (void)image_index; return ""; }
static inline intptr_t _dyld_get_image_vmaddr_slide(uint32_t image_index) { (void)image_index; return 0; }
static inline const void *_dyld_get_image_header(uint32_t image_index) { (void)image_index; return NULL; }

#endif // PG_WIN_MACHO_DYLD_H

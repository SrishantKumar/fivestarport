#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>

typedef int kern_return_t;
typedef int mach_port_t;
typedef int task_t;
typedef int *task_info_t;
typedef unsigned int mach_msg_type_number_t;
typedef unsigned int natural_t;
typedef uint64_t vm_address_t;
typedef uint64_t vm_size_t;
typedef int *vm_region_recurse_info_t;

#define KERN_SUCCESS 0
#define TASK_VM_INFO 22
#define TASK_BASIC_INFO 5
#define vm_page_size 4096

typedef struct {
    int is_submap;
    uint64_t pages_dirtied;
    uint64_t pages_swapped_out;
    unsigned int user_tag;
} vm_region_submap_info_data_64_t;
#define VM_REGION_SUBMAP_INFO_COUNT_64 (sizeof(vm_region_submap_info_data_64_t) / sizeof(uint32_t))

static inline kern_return_t vm_region_recurse_64(mach_port_t target_task, vm_address_t *address, vm_size_t *size,
                                                 natural_t *nesting_depth, vm_region_recurse_info_t info,
                                                 mach_msg_type_number_t *infoCnt) {
    (void)target_task; (void)address; (void)size; (void)nesting_depth; (void)info; (void)infoCnt;
    return -1;
}

typedef struct {
    uint64_t virtual_size;
    uint64_t resident_size;
    uint64_t resident_size_max;
    uint64_t phys_footprint;
    uint64_t internal;
    uint64_t compressed;
    uint64_t external;
} task_vm_info_data_t;

#define TASK_VM_INFO_COUNT (sizeof(task_vm_info_data_t) / sizeof(uint32_t))

static inline mach_port_t mach_task_self(void) { return 0; }
static inline kern_return_t task_info(mach_port_t t, int f, task_info_t info, mach_msg_type_number_t *c) {
    (void)t; (void)f; (void)c;
    if (info) memset(info, 0, sizeof(task_vm_info_data_t));
    return KERN_SUCCESS;
}

typedef struct {
    uint64_t active_count, inactive_count, wire_count, free_count, speculative_count, compressor_page_count;
} vm_statistics64_data_t;
#define HOST_VM_INFO64 4
#define HOST_VM_INFO64_COUNT (sizeof(vm_statistics64_data_t) / sizeof(uint32_t))
static inline mach_port_t mach_host_self(void) { return 0; }
static inline kern_return_t host_statistics64(mach_port_t h, int f, int *info, mach_msg_type_number_t *c) {
    (void)h; (void)f; (void)c;
    if (info) memset(info, 0, sizeof(vm_statistics64_data_t));
    return KERN_SUCCESS;
}

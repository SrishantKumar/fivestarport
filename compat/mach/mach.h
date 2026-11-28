#pragma once
#include <windows.h>
#include <stdint.h>

typedef int kern_return_t;
typedef int mach_port_t;
typedef int task_t;
typedef int *task_info_t;
typedef unsigned int mach_msg_type_number_t;
#define KERN_SUCCESS 0
#define TASK_VM_INFO 22
#define TASK_BASIC_INFO 5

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

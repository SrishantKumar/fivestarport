#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void pg_net_set_config(const char *rendezvous_url, int server_id, const char *worker_dir);
uint32_t pg_net_get_pid(void);
uint32_t pg_net_start(void *wasm_mem_base, size_t wasm_mem_bytes, uint64_t shared_offset);
uint32_t pg_net_ghost_start(uint64_t block_offset, uint64_t amb_offset);
void pg_net_ui(const char *label, int ready);
double pg_net_epoch_ms(void);
double pg_net_utc_ms(void);

#ifdef __cplusplus
}
#endif

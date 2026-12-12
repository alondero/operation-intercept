#pragma once
#include <cstdint>

// Generic Resource Manager host boundary. Handles remain Macintosh tokens;
// ownership, heap compaction, resource-map and purge behavior stay outside
// the static game-logic contract.
struct ResourceRuntime {
    void (*release_resource)(uint32_t resource_handle);
    void (*changed_resource)(uint32_t resource_handle);
    void (*write_resource)(uint32_t resource_handle);
    uint32_t (*get_resource)(uint32_t type, uint16_t resource_id);
    uint32_t (*get_handle_size)(uint32_t resource_handle);
    uint32_t (*new_handle)(uint32_t byte_count);
    void (*use_res_file)(uint16_t reference);
    void (*add_resource)(uint32_t resource_handle, uint32_t type,
                         uint16_t resource_id, uint32_t name_address);
    void (*hlock)(uint32_t resource_handle);
};
extern const ResourceRuntime* g_resource_runtime;

uint32_t mac_newhandle_host(uint32_t byte_count);
uint32_t mac_resource_get_resource(uint32_t type, uint16_t resource_id);
uint32_t mac_resource_get_handle_size(uint32_t resource_handle);
uint32_t mac_resource_new_handle(uint32_t byte_count);
void mac_resource_use_res_file(uint16_t reference);
void mac_resource_add_resource(uint32_t resource_handle, uint32_t type,
                               uint16_t resource_id, uint32_t name_address);
void mac_resource_hlock(uint32_t resource_handle);
void mac_resource_release_resource(uint32_t resource_handle);

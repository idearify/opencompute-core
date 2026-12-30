#ifndef OCC_PLUGIN_H
#define OCC_PLUGIN_H

#include "occ.h"

#if defined(_WIN32) || defined(__CYGWIN__)
  #define OCC_PLUGIN_EXPORT __declspec(dllexport)
#else
  #if defined(__GNUC__) || defined(__clang__)
    #define OCC_PLUGIN_EXPORT __attribute__((visibility("default")))
  #else
    #define OCC_PLUGIN_EXPORT
  #endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_PLUGIN_ABI_VERSION 1u

typedef struct occ_table_request_t {
    const char* table_name;             /* e.g., "math.linalg.v1", "comm.collective.v1" */
    uint32_t min_version;
    const occ_ext_header_t* p_next;
} occ_table_request_t;

typedef struct occ_plugin_vtable_t {
    uint32_t abi_version;
    const char* implementation_tag;     /* Self-reported label; never used to gate loading */

    uint32_t     (*query_extension)(const char* ext_name);
    void*        (*get_proc_address)(const char* symbol_name);
    occ_status_t (*acquire_table)(occ_device_handle device, const occ_table_request_t* req,
                                  void** out_table_struct);

    occ_status_t (*device_create)(uint32_t index, occ_device_handle* out_device);
    void         (*device_destroy)(occ_device_handle device);
    occ_status_t (*stream_create)(occ_device_handle device, occ_stream_handle* out_stream);
    occ_status_t (*stream_synchronize)(occ_stream_handle stream);
    void         (*stream_destroy)(occ_stream_handle stream);
    occ_status_t (*malloc_dev)(occ_device_handle device, size_t bytes, void** out_ptr);
    occ_status_t (*free_dev)(occ_device_handle device, void* ptr);
    occ_status_t (*memcpy_h2d_async)(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
    occ_status_t (*memcpy_d2h_async)(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
    occ_status_t (*module_load_payload)(occ_device_handle device, const occ_payload_desc_t* payload,
                                        occ_module_handle* out_module);
    occ_status_t (*kernel_get)(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel);
    occ_status_t (*launch_kernel)(occ_stream_handle stream, occ_kernel_handle kernel,
                                  occ_launch_config_t cfg, void** kernel_args, size_t arg_count);

    /* Optional trailing v1.x hooks (NULL-safe in loader for strict v1 plug-ins) */
    void         (*module_destroy)(occ_module_handle module);
    void         (*kernel_destroy)(occ_kernel_handle kernel);
    uint32_t     (*get_device_count)(void);
} occ_plugin_vtable_t;

/* Single discovery entry point exported by any conforming plug-in binary. */
typedef occ_status_t (*occ_plugin_bind_fn)(uint32_t host_abi_version,
                                           const occ_ext_header_t* p_next,
                                           const occ_plugin_vtable_t** out_vtable);

OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(uint32_t host_abi_version,
                                               const occ_ext_header_t* p_next,
                                               const occ_plugin_vtable_t** out_vtable);

#ifdef __cplusplus
}
#endif
#endif /* OCC_PLUGIN_H */

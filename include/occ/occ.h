#ifndef OCC_H
#define OCC_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) || defined(__CYGWIN__)
  #if defined(OCC_BUILDING_SHARED)
    #define OCC_API __declspec(dllexport)
  #elif defined(OCC_USING_SHARED)
    #define OCC_API __declspec(dllimport)
  #else
    #define OCC_API
  #endif
#else
  #if defined(__GNUC__) || defined(__clang__)
    #define OCC_API __attribute__((visibility("default")))
  #else
    #define OCC_API
  #endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_API_VERSION_1_0 0x00010000u

typedef enum occ_status_t {
    OCC_SUCCESS = 0,
    OCC_ERROR_INVALID_ARG = 1,
    OCC_ERROR_OUT_OF_MEMORY = 2,
    OCC_ERROR_DEVICE_LOST = 3,
    OCC_ERROR_UNSUPPORTED = 4,
    OCC_ERROR_INCOMPATIBLE_PAYLOAD = 5
} occ_status_t;

typedef struct occ_ext_header_t {
    uint32_t struct_type;               /* Registered or namespaced extension struct ID */
    uint32_t required;                  /* Non-zero: fail if provider does not recognize */
    const struct occ_ext_header_t* p_next;
} occ_ext_header_t;

typedef struct occ_instance_t* occ_instance_handle;
typedef struct occ_device_t* occ_device_handle;
typedef struct occ_stream_t* occ_stream_handle;
typedef struct occ_module_t* occ_module_handle;
typedef struct occ_kernel_t* occ_kernel_handle;

typedef struct occ_payload_desc_t {
    const char* format_tag;             /* e.g., "occ.ir.v1", "occ.pir.v1", or provider tag */
    const void* bytes;
    size_t size;
    const occ_ext_header_t* p_next;
} occ_payload_desc_t;

typedef struct occ_launch_config_t {
    uint32_t grid_x, grid_y, grid_z;
    uint32_t block_x, block_y, block_z;
    uint32_t shared_mem_bytes;
    const occ_ext_header_t* p_next;
} occ_launch_config_t;

typedef struct occ_device_info_t {
    char provider_id[128];
    char implementation_tag[128];
    uint32_t abi_version;
    uint32_t max_block_threads;
    uint32_t max_shared_mem_bytes;
    uint32_t local_device_index;
} occ_device_info_t;

/* Core runtime lifecycle & capability discovery */
OCC_API occ_status_t occ_init(const occ_ext_header_t* p_next, uint32_t* device_count);
OCC_API void         occ_shutdown(void);

OCC_API const char*  occ_status_string(occ_status_t status);
OCC_API occ_status_t occ_device_get_info(uint32_t index, occ_device_info_t* out_info);
OCC_API occ_status_t occ_query_extension(uint32_t device_index, const char* ext_name, uint32_t* out_version);
OCC_API void*        occ_get_proc_address(const char* symbol_name);

/* Devices & streams */
OCC_API occ_status_t occ_device_create(uint32_t index, occ_device_handle* out_device);
OCC_API void         occ_device_destroy(occ_device_handle device);

OCC_API occ_status_t occ_stream_create(occ_device_handle device, occ_stream_handle* out_stream);
OCC_API occ_status_t occ_stream_synchronize(occ_stream_handle stream);
OCC_API void         occ_stream_destroy(occ_stream_handle stream);

/* Memory management & transfers */
OCC_API occ_status_t occ_malloc(occ_device_handle device, size_t bytes, void** out_ptr);
OCC_API occ_status_t occ_free(occ_device_handle device, void* ptr);
OCC_API occ_status_t occ_memcpy_h2d_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
OCC_API occ_status_t occ_memcpy_d2h_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes);

/* Modules, multi-payload fallback bundles & kernels */
OCC_API occ_status_t occ_module_load_payload(occ_device_handle device, const occ_payload_desc_t* payload,
                                             occ_module_handle* out_module);
OCC_API occ_status_t occ_module_load_bundle(occ_device_handle device, const occ_payload_desc_t* payloads,
                                            size_t payload_count, occ_module_handle* out_module,
                                            size_t* out_selected_index);
OCC_API void         occ_module_destroy(occ_module_handle module);

OCC_API occ_status_t occ_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel);
OCC_API void         occ_kernel_destroy(occ_kernel_handle kernel);

OCC_API occ_status_t occ_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                                       occ_launch_config_t cfg, void** kernel_args, size_t arg_count);

/* Optional versioned library function table acquisition */
OCC_API occ_status_t occ_acquire_table(occ_device_handle device, const char* table_name,
                                       uint32_t min_version, const occ_ext_header_t* p_next,
                                       void** out_table_struct);

#ifdef __cplusplus
}
#endif
#endif /* OCC_H */

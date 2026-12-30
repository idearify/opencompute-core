/*
 * OpenCompute Core (OCC) — Generic Accelerator Plug-In Bring-Up Template
 *
 * Replace the stub bodies below with calls into your hardware driver,
 * command queue, DMA engine, or ISA JIT compiler.
 *
 * Single required exported symbol: occ_plugin_bind
 */

#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include <stdlib.h>
#include <string.h>

typedef struct tpl_device_t { uint32_t index; } tpl_device_t;
typedef struct tpl_stream_t { tpl_device_t* dev; } tpl_stream_t;

static uint32_t tpl_query_extension(const char* ext_name) {
    (void)ext_name;
    /* Return extension version (> 0) for each advertised extension. */
    return 0;
}

static void* tpl_get_proc_address(const char* symbol_name) {
    (void)symbol_name;
    return NULL;
}

static occ_status_t tpl_acquire_table(occ_device_handle device, const occ_table_request_t* req,
                                      void** out_table_struct) {
    (void)device; (void)req; (void)out_table_struct;
    return OCC_ERROR_UNSUPPORTED;
}

static occ_status_t tpl_device_create(uint32_t index, occ_device_handle* out_device) {
    tpl_device_t* d;
    if (!out_device) return OCC_ERROR_INVALID_ARG;
    d = (tpl_device_t*)calloc(1, sizeof(*d));
    if (!d) return OCC_ERROR_OUT_OF_MEMORY;
    d->index = index;
    *out_device = (occ_device_handle)d;
    return OCC_SUCCESS;
}

static void tpl_device_destroy(occ_device_handle device) { free(device); }

static occ_status_t tpl_stream_create(occ_device_handle device, occ_stream_handle* out_stream) {
    tpl_stream_t* s;
    if (!device || !out_stream) return OCC_ERROR_INVALID_ARG;
    s = (tpl_stream_t*)calloc(1, sizeof(*s));
    if (!s) return OCC_ERROR_OUT_OF_MEMORY;
    s->dev = (tpl_device_t*)device;
    *out_stream = (occ_stream_handle)s;
    return OCC_SUCCESS;
}

static occ_status_t tpl_stream_sync(occ_stream_handle stream) {
    return stream ? OCC_SUCCESS : OCC_ERROR_INVALID_ARG;
}

static void tpl_stream_destroy(occ_stream_handle stream) { free(stream); }

static occ_status_t tpl_malloc_dev(occ_device_handle device, size_t bytes, void** out_ptr) {
    void* p;
    if (!device || !out_ptr || bytes == 0) return OCC_ERROR_INVALID_ARG;
    p = malloc(bytes);
    if (!p) return OCC_ERROR_OUT_OF_MEMORY;
    *out_ptr = p;
    return OCC_SUCCESS;
}

static occ_status_t tpl_free_dev(occ_device_handle device, void* ptr) {
    if (!device) return OCC_ERROR_INVALID_ARG;
    free(ptr);
    return OCC_SUCCESS;
}

static occ_status_t tpl_memcpy_h2d(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream || (bytes > 0 && (!dst || !src))) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) memcpy(dst, src, bytes);
    return OCC_SUCCESS;
}

static occ_status_t tpl_memcpy_d2h(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream || (bytes > 0 && (!dst || !src))) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) memcpy(dst, src, bytes);
    return OCC_SUCCESS;
}

static occ_status_t tpl_module_load(occ_device_handle device, const occ_payload_desc_t* payload,
                                    occ_module_handle* out_module) {
    (void)device; (void)out_module;
    if (!payload || !payload->format_tag) return OCC_ERROR_INVALID_ARG;
    /* Check payload->format_tag (e.g., "x.my_accel.bin" or "occ.pir.v1"). */
    return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
}

static occ_status_t tpl_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel) {
    (void)module; (void)name; (void)out_kernel;
    return OCC_ERROR_UNSUPPORTED;
}

static occ_status_t tpl_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                                      occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    (void)stream; (void)kernel; (void)cfg; (void)kernel_args; (void)arg_count;
    return OCC_ERROR_UNSUPPORTED;
}

static uint32_t tpl_device_count(void) { return 1u; }

static const occ_plugin_vtable_t g_tpl_vtable = {
    OCC_PLUGIN_ABI_VERSION,
    "x.example.plugin-template/0.1",
    tpl_query_extension,
    tpl_get_proc_address,
    tpl_acquire_table,
    tpl_device_create,
    tpl_device_destroy,
    tpl_stream_create,
    tpl_stream_sync,
    tpl_stream_destroy,
    tpl_malloc_dev,
    tpl_free_dev,
    tpl_memcpy_h2d,
    tpl_memcpy_d2h,
    tpl_module_load,
    tpl_kernel_get,
    tpl_launch_kernel,
    NULL, /* module_destroy (optional) */
    NULL, /* kernel_destroy (optional) */
    tpl_device_count
};

OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(uint32_t host_abi_version,
                                               const occ_ext_header_t* p_next,
                                               const occ_plugin_vtable_t** out_vtable) {
    (void)p_next;
    if (!out_vtable || host_abi_version != OCC_PLUGIN_ABI_VERSION) {
        return OCC_ERROR_INVALID_ARG;
    }
    *out_vtable = &g_tpl_vtable;
    return OCC_SUCCESS;
}

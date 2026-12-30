#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include "occ/occ_ext.h"
#include "../../compiler/ir_vm.h"
#include <stdlib.h>
#include <string.h>

typedef struct ref_device_t { uint32_t index; } ref_device_t;
typedef struct ref_stream_t { ref_device_t* dev; } ref_stream_t;
typedef struct ref_module_t { occ_ir_module_t mod; } ref_module_t;
typedef struct ref_kernel_t { occ_ir_kernel_t kernel; } ref_kernel_t;

static const uint32_t g_supported_exts[] = {
    OCC_EXT_TYPE_STREAM_PRIORITY,
    OCC_EXT_TYPE_PAYLOAD_HINT,
    OCC_EXT_TYPE_FP8_SCALING,
    OCC_EXT_TYPE_COLLECTIVE_CONFIG,
};

static occ_status_t local_validate_chain(const occ_ext_header_t* p_next) {
    const occ_ext_header_t* cur = p_next;
    uint32_t depth = 0;
    while (cur != NULL) {
        size_t i;
        int ok = 0;
        if (++depth > OCC_EXT_CHAIN_MAX_DEPTH || cur->struct_type == 0) {
            return OCC_ERROR_INVALID_ARG;
        }
        for (i = 0; i < sizeof(g_supported_exts) / sizeof(g_supported_exts[0]); ++i) {
            if (g_supported_exts[i] == cur->struct_type) { ok = 1; break; }
        }
        if (!ok && cur->required != 0) return OCC_ERROR_UNSUPPORTED;
        cur = cur->p_next;
    }
    return OCC_SUCCESS;
}

static uint32_t ref_query_extension(const char* ext_name) {
    if (!ext_name) return 0;
    if (strcmp(ext_name, "occ.ext.ref_cpu") == 0) return 1;
    if (strcmp(ext_name, "occ.ext.fp8_fp4") == 0) return 1;
    if (strcmp(ext_name, "occ.ext.collectives") == 0) return 1;
    return 0;
}

static const char* ref_ping(void) {
    return "occ.ref_cpu.v1";
}

static void* ref_get_proc_address(const char* symbol_name) {
    if (!symbol_name) return NULL;
    if (strcmp(symbol_name, "occ_ref_cpu_ping") == 0) return (void*)&ref_ping;
    return NULL;
}

/* math.linalg.v1 reference implementations */
static occ_status_t ref_axpy_f32(occ_stream_handle stream, size_t n, float alpha,
                                 const float* x, float* y) {
    size_t i;
    (void)stream;
    if (!x || !y) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < n; ++i) {
        y[i] = alpha * x[i] + y[i];
    }
    return OCC_SUCCESS;
}

static occ_status_t ref_gemm_f32(occ_stream_handle stream, size_t m, size_t n, size_t k,
                                 float alpha, const float* a, const float* b,
                                 float beta, float* c) {
    size_t i, j, p;
    (void)stream;
    if (!a || !b || !c) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < m; ++i) {
        for (j = 0; j < n; ++j) {
            float acc = 0.0f;
            for (p = 0; p < k; ++p) {
                acc += a[i * k + p] * b[p * n + j];
            }
            c[i * n + j] = alpha * acc + beta * c[i * n + j];
        }
    }
    return OCC_SUCCESS;
}

static occ_status_t ref_dot_f32(occ_stream_handle stream, size_t n,
                                const float* x, const float* y, float* out_scalar) {
    size_t i;
    float acc = 0.0f;
    (void)stream;
    if (!x || !y || !out_scalar) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < n; ++i) {
        acc += x[i] * y[i];
    }
    *out_scalar = acc;
    return OCC_SUCCESS;
}

static occ_math_linalg_v1_t g_linalg_table = {
    1u,
    ref_axpy_f32,
    ref_gemm_f32,
    ref_dot_f32
};

/* comm.collective.v1 reference loopback implementation */
static occ_status_t ref_allreduce_f32(occ_stream_handle stream, size_t count,
                                      const float* send_buf, float* recv_buf,
                                      uint32_t rank_count) {
    size_t i;
    (void)stream;
    if (!send_buf || !recv_buf || rank_count == 0) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < count; ++i) {
        recv_buf[i] = send_buf[i] * (float)rank_count;
    }
    return OCC_SUCCESS;
}

static occ_comm_collective_v1_t g_comm_table = {
    1u,
    ref_allreduce_f32
};

static occ_status_t ref_acquire_table(occ_device_handle device, const occ_table_request_t* req,
                                      void** out_table_struct) {
    (void)device;
    if (!req || !req->table_name || !out_table_struct) return OCC_ERROR_INVALID_ARG;
    if (req->p_next) {
        occ_status_t vst = local_validate_chain(req->p_next);
        if (vst != OCC_SUCCESS) return vst;
    }
    if (strcmp(req->table_name, "math.linalg.v1") == 0 && req->min_version <= 1u) {
        *out_table_struct = &g_linalg_table;
        return OCC_SUCCESS;
    }
    if (strcmp(req->table_name, "comm.collective.v1") == 0 && req->min_version <= 1u) {
        *out_table_struct = &g_comm_table;
        return OCC_SUCCESS;
    }
    return OCC_ERROR_UNSUPPORTED;
}

static occ_status_t ref_device_create(uint32_t index, occ_device_handle* out_device) {
    ref_device_t* d;
    if (!out_device || index > 0) return OCC_ERROR_INVALID_ARG;
    d = (ref_device_t*)calloc(1, sizeof(*d));
    if (!d) return OCC_ERROR_OUT_OF_MEMORY;
    d->index = index;
    *out_device = (occ_device_handle)d;
    return OCC_SUCCESS;
}

static void ref_device_destroy(occ_device_handle device) {
    free(device);
}

static occ_status_t ref_stream_create(occ_device_handle device, occ_stream_handle* out_stream) {
    ref_stream_t* s;
    if (!device || !out_stream) return OCC_ERROR_INVALID_ARG;
    s = (ref_stream_t*)calloc(1, sizeof(*s));
    if (!s) return OCC_ERROR_OUT_OF_MEMORY;
    s->dev = (ref_device_t*)device;
    *out_stream = (occ_stream_handle)s;
    return OCC_SUCCESS;
}

static occ_status_t ref_stream_sync(occ_stream_handle stream) {
    return stream ? OCC_SUCCESS : OCC_ERROR_INVALID_ARG;
}

static void ref_stream_destroy(occ_stream_handle stream) {
    free(stream);
}

static occ_status_t ref_malloc_dev(occ_device_handle device, size_t bytes, void** out_ptr) {
    void* p;
    if (!device || !out_ptr || bytes == 0) return OCC_ERROR_INVALID_ARG;
    p = calloc(1, bytes);
    if (!p) return OCC_ERROR_OUT_OF_MEMORY;
    *out_ptr = p;
    return OCC_SUCCESS;
}

static occ_status_t ref_free_dev(occ_device_handle device, void* ptr) {
    if (!device) return OCC_ERROR_INVALID_ARG;
    free(ptr);
    return OCC_SUCCESS;
}

static occ_status_t ref_memcpy_h2d(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) {
        if (!dst || !src) return OCC_ERROR_INVALID_ARG;
        memcpy(dst, src, bytes);
    }
    return OCC_SUCCESS;
}

static occ_status_t ref_memcpy_d2h(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) {
        if (!dst || !src) return OCC_ERROR_INVALID_ARG;
        memcpy(dst, src, bytes);
    }
    return OCC_SUCCESS;
}

static occ_status_t ref_module_load(occ_device_handle device, const occ_payload_desc_t* payload,
                                    occ_module_handle* out_module) {
    ref_module_t* m;
    occ_status_t st;
    if (!device || !payload || !payload->format_tag || !out_module) return OCC_ERROR_INVALID_ARG;
    if (payload->p_next) {
        st = local_validate_chain(payload->p_next);
        if (st != OCC_SUCCESS) return st;
    }
    if (strcmp(payload->format_tag, "occ.ir.v1") != 0) {
        return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
    }
    m = (ref_module_t*)calloc(1, sizeof(*m));
    if (!m) return OCC_ERROR_OUT_OF_MEMORY;
    st = occ_ir_parse_text((const char*)payload->bytes, payload->size, &m->mod);
    if (st != OCC_SUCCESS) {
        free(m);
        return st;
    }
    *out_module = (occ_module_handle)m;
    return OCC_SUCCESS;
}

static void ref_module_destroy(occ_module_handle module) {
    free(module);
}

static occ_status_t ref_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel) {
    ref_module_t* m = (ref_module_t*)module;
    const occ_ir_kernel_t* found;
    ref_kernel_t* k;
    if (!m || !name || !out_kernel) return OCC_ERROR_INVALID_ARG;
    found = occ_ir_find_kernel(&m->mod, name);
    if (!found) return OCC_ERROR_INVALID_ARG;
    k = (ref_kernel_t*)calloc(1, sizeof(*k));
    if (!k) return OCC_ERROR_OUT_OF_MEMORY;
    k->kernel = *found;
    *out_kernel = (occ_kernel_handle)k;
    return OCC_SUCCESS;
}

static void ref_kernel_destroy(occ_kernel_handle kernel) {
    free(kernel);
}

static occ_status_t ref_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                                      occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    ref_kernel_t* k = (ref_kernel_t*)kernel;
    if (!stream || !k) return OCC_ERROR_INVALID_ARG;
    if (cfg.p_next) {
        occ_status_t vst = local_validate_chain(cfg.p_next);
        if (vst != OCC_SUCCESS) return vst;
    }
    return occ_ir_execute_kernel(&k->kernel, cfg, kernel_args, arg_count);
}

static uint32_t ref_device_count(void) {
    return 1u;
}

static const occ_plugin_vtable_t g_ref_vtable = {
    OCC_PLUGIN_ABI_VERSION,
    "occ-ref-cpu/1.0",
    ref_query_extension,
    ref_get_proc_address,
    ref_acquire_table,
    ref_device_create,
    ref_device_destroy,
    ref_stream_create,
    ref_stream_sync,
    ref_stream_destroy,
    ref_malloc_dev,
    ref_free_dev,
    ref_memcpy_h2d,
    ref_memcpy_d2h,
    ref_module_load,
    ref_kernel_get,
    ref_launch_kernel,
    ref_module_destroy,
    ref_kernel_destroy,
    ref_device_count
};

OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(uint32_t host_abi_version,
                                               const occ_ext_header_t* p_next,
                                               const occ_plugin_vtable_t** out_vtable) {
    if (!out_vtable || host_abi_version != OCC_PLUGIN_ABI_VERSION) {
        return OCC_ERROR_INVALID_ARG;
    }
    if (p_next) {
        occ_status_t vst = local_validate_chain(p_next);
        if (vst != OCC_SUCCESS) return vst;
    }
    *out_vtable = &g_ref_vtable;
    return OCC_SUCCESS;
}

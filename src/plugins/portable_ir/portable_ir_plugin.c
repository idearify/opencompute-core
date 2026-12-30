#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include "occ/occ_ext.h"
#include "../../compiler/ir_vm.h"
#include <stdlib.h>
#include <string.h>

typedef struct pir_device_t { uint32_t index; } pir_device_t;
typedef struct pir_stream_t { pir_device_t* dev; } pir_stream_t;
typedef struct pir_module_t { occ_ir_module_t mod; } pir_module_t;
typedef struct pir_kernel_t { occ_ir_kernel_t kernel; } pir_kernel_t;

static const uint32_t g_supported_exts[] = {
    OCC_EXT_TYPE_STREAM_PRIORITY,
    OCC_EXT_TYPE_PAYLOAD_HINT,
    OCC_EXT_TYPE_ASYNC_DMA,
};

static occ_status_t pir_validate_chain(const occ_ext_header_t* p_next) {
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

static uint32_t pir_query_extension(const char* ext_name) {
    if (!ext_name) return 0;
    if (strcmp(ext_name, "occ.ext.portable_ir") == 0) return 1;
    if (strcmp(ext_name, "occ.ext.async_dma") == 0) return 1;
    return 0;
}

static void* pir_get_proc_address(const char* symbol_name) {
    (void)symbol_name;
    return NULL;
}

static occ_status_t pir_axpy_f32(occ_stream_handle stream, size_t n, float alpha,
                                 const float* x, float* y) {
    size_t i;
    (void)stream;
    if (!x || !y) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < n; ++i) y[i] = alpha * x[i] + y[i];
    return OCC_SUCCESS;
}

static occ_status_t pir_gemm_f32(occ_stream_handle stream, size_t m, size_t n, size_t k,
                                 float alpha, const float* a, const float* b,
                                 float beta, float* c) {
    size_t i, j, p;
    (void)stream;
    if (!a || !b || !c) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < m; ++i) {
        for (j = 0; j < n; ++j) {
            float acc = 0.0f;
            for (p = 0; p < k; ++p) acc += a[i * k + p] * b[p * n + j];
            c[i * n + j] = alpha * acc + beta * c[i * n + j];
        }
    }
    return OCC_SUCCESS;
}

static occ_status_t pir_dot_f32(occ_stream_handle stream, size_t n,
                                const float* x, const float* y, float* out_scalar) {
    size_t i;
    float acc = 0.0f;
    (void)stream;
    if (!x || !y || !out_scalar) return OCC_ERROR_INVALID_ARG;
    for (i = 0; i < n; ++i) acc += x[i] * y[i];
    *out_scalar = acc;
    return OCC_SUCCESS;
}

static occ_math_linalg_v1_t g_pir_linalg = {
    1u,
    pir_axpy_f32,
    pir_gemm_f32,
    pir_dot_f32
};

static occ_status_t pir_acquire_table(occ_device_handle device, const occ_table_request_t* req,
                                      void** out_table_struct) {
    (void)device;
    if (!req || !req->table_name || !out_table_struct) return OCC_ERROR_INVALID_ARG;
    if (strcmp(req->table_name, "math.linalg.v1") == 0 && req->min_version <= 1u) {
        *out_table_struct = &g_pir_linalg;
        return OCC_SUCCESS;
    }
    return OCC_ERROR_UNSUPPORTED;
}

static occ_status_t pir_device_create(uint32_t index, occ_device_handle* out_device) {
    pir_device_t* d;
    if (!out_device || index > 0) return OCC_ERROR_INVALID_ARG;
    d = (pir_device_t*)calloc(1, sizeof(*d));
    if (!d) return OCC_ERROR_OUT_OF_MEMORY;
    d->index = index;
    *out_device = (occ_device_handle)d;
    return OCC_SUCCESS;
}

static void pir_device_destroy(occ_device_handle device) { free(device); }

static occ_status_t pir_stream_create(occ_device_handle device, occ_stream_handle* out_stream) {
    pir_stream_t* s;
    if (!device || !out_stream) return OCC_ERROR_INVALID_ARG;
    s = (pir_stream_t*)calloc(1, sizeof(*s));
    if (!s) return OCC_ERROR_OUT_OF_MEMORY;
    s->dev = (pir_device_t*)device;
    *out_stream = (occ_stream_handle)s;
    return OCC_SUCCESS;
}

static occ_status_t pir_stream_sync(occ_stream_handle stream) {
    return stream ? OCC_SUCCESS : OCC_ERROR_INVALID_ARG;
}

static void pir_stream_destroy(occ_stream_handle stream) { free(stream); }

static occ_status_t pir_malloc_dev(occ_device_handle device, size_t bytes, void** out_ptr) {
    void* p;
    if (!device || !out_ptr || bytes == 0) return OCC_ERROR_INVALID_ARG;
    p = calloc(1, bytes);
    if (!p) return OCC_ERROR_OUT_OF_MEMORY;
    *out_ptr = p;
    return OCC_SUCCESS;
}

static occ_status_t pir_free_dev(occ_device_handle device, void* ptr) {
    if (!device) return OCC_ERROR_INVALID_ARG;
    free(ptr);
    return OCC_SUCCESS;
}

static occ_status_t pir_memcpy_h2d(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) {
        if (!dst || !src) return OCC_ERROR_INVALID_ARG;
        memcpy(dst, src, bytes);
    }
    return OCC_SUCCESS;
}

static occ_status_t pir_memcpy_d2h(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    if (bytes > 0) {
        if (!dst || !src) return OCC_ERROR_INVALID_ARG;
        memcpy(dst, src, bytes);
    }
    return OCC_SUCCESS;
}

static occ_status_t pir_module_load(occ_device_handle device, const occ_payload_desc_t* payload,
                                    occ_module_handle* out_module) {
    pir_module_t* m;
    occ_status_t st;
    if (!device || !payload || !payload->format_tag || !out_module) return OCC_ERROR_INVALID_ARG;
    if (payload->p_next) {
        st = pir_validate_chain(payload->p_next);
        if (st != OCC_SUCCESS) return st;
    }

    if (strcmp(payload->format_tag, "occ.pir.v1") == 0) {
        m = (pir_module_t*)calloc(1, sizeof(*m));
        if (!m) return OCC_ERROR_OUT_OF_MEMORY;
        st = occ_pir_decode((const uint8_t*)payload->bytes, payload->size, &m->mod);
        if (st != OCC_SUCCESS) { free(m); return st; }
        *out_module = (occ_module_handle)m;
        return OCC_SUCCESS;
    }
    if (strcmp(payload->format_tag, "occ.ir.v1") == 0) {
        m = (pir_module_t*)calloc(1, sizeof(*m));
        if (!m) return OCC_ERROR_OUT_OF_MEMORY;
        st = occ_ir_parse_text((const char*)payload->bytes, payload->size, &m->mod);
        if (st != OCC_SUCCESS) { free(m); return st; }
        (void)occ_ir_pass_fuse_fma_mod(&m->mod);
        *out_module = (occ_module_handle)m;
        return OCC_SUCCESS;
    }
    if (strcmp(payload->format_tag, "occ.spirv.v1") == 0) {
        uint32_t magic = 0;
        if (!payload->bytes || payload->size < 20) return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
        memcpy(&magic, payload->bytes, 4);
        if (magic != OCC_SPIRV_MAGIC) return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
        /* Envelope validated; execution requires a SPIR-V runtime JIT plug-in. */
        return OCC_ERROR_UNSUPPORTED;
    }
    return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
}

static void pir_module_destroy(occ_module_handle module) { free(module); }

static occ_status_t pir_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel) {
    pir_module_t* m = (pir_module_t*)module;
    const occ_ir_kernel_t* found;
    pir_kernel_t* k;
    if (!m || !name || !out_kernel) return OCC_ERROR_INVALID_ARG;
    found = occ_ir_find_kernel(&m->mod, name);
    if (!found) return OCC_ERROR_INVALID_ARG;
    k = (pir_kernel_t*)calloc(1, sizeof(*k));
    if (!k) return OCC_ERROR_OUT_OF_MEMORY;
    k->kernel = *found;
    *out_kernel = (occ_kernel_handle)k;
    return OCC_SUCCESS;
}

static void pir_kernel_destroy(occ_kernel_handle kernel) { free(kernel); }

static occ_status_t pir_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                                      occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    pir_kernel_t* k = (pir_kernel_t*)kernel;
    if (!stream || !k) return OCC_ERROR_INVALID_ARG;
    if (cfg.p_next) {
        occ_status_t vst = pir_validate_chain(cfg.p_next);
        if (vst != OCC_SUCCESS) return vst;
    }
    return occ_ir_execute_kernel(&k->kernel, cfg, kernel_args, arg_count);
}

static uint32_t pir_device_count(void) { return 1u; }

static const occ_plugin_vtable_t g_pir_vtable = {
    OCC_PLUGIN_ABI_VERSION,
    "occ-portable-ir/1.0",
    pir_query_extension,
    pir_get_proc_address,
    pir_acquire_table,
    pir_device_create,
    pir_device_destroy,
    pir_stream_create,
    pir_stream_sync,
    pir_stream_destroy,
    pir_malloc_dev,
    pir_free_dev,
    pir_memcpy_h2d,
    pir_memcpy_d2h,
    pir_module_load,
    pir_kernel_get,
    pir_launch_kernel,
    pir_module_destroy,
    pir_kernel_destroy,
    pir_device_count
};

OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(uint32_t host_abi_version,
                                               const occ_ext_header_t* p_next,
                                               const occ_plugin_vtable_t** out_vtable) {
    if (!out_vtable || host_abi_version != OCC_PLUGIN_ABI_VERSION) {
        return OCC_ERROR_INVALID_ARG;
    }
    if (p_next) {
        occ_status_t vst = pir_validate_chain(p_next);
        if (vst != OCC_SUCCESS) return vst;
    }
    *out_vtable = &g_pir_vtable;
    return OCC_SUCCESS;
}

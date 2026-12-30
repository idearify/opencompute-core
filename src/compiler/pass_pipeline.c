#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "occ/occ_ext.h"
#include "ir_vm.h"
#include <stdlib.h>
#include <string.h>

#define OCC_MAX_PASSES 32

typedef struct pass_entry_t {
    char name[64];
    occ_pass_fn fn;
    void* user_data;
} pass_entry_t;

struct occ_pipeline_t {
    pass_entry_t passes[OCC_MAX_PASSES];
    uint32_t count;
};

static occ_status_t builtin_validate(const occ_ir_buffer_t* in, occ_ir_buffer_t* out, void* ud) {
    occ_ir_module_t mod;
    occ_status_t st;
    (void)ud;
    if (!in || !out || !in->data) return OCC_ERROR_INVALID_ARG;
    st = occ_ir_parse_text((const char*)in->data, in->size, &mod);
    if (st != OCC_SUCCESS) return st;
    out->data = (uint8_t*)malloc(in->size + 1);
    if (!out->data) return OCC_ERROR_OUT_OF_MEMORY;
    memcpy(out->data, in->data, in->size);
    out->data[in->size] = '\0';
    out->size = in->size;
    strncpy(out->format_tag, "occ.ir.v1", sizeof(out->format_tag) - 1);
    return OCC_SUCCESS;
}

static occ_status_t builtin_fuse_fma(const occ_ir_buffer_t* in, occ_ir_buffer_t* out, void* ud) {
    occ_ir_module_t mod;
    char* text = NULL;
    size_t text_sz = 0;
    occ_status_t st;
    (void)ud;
    if (!in || !out || !in->data) return OCC_ERROR_INVALID_ARG;
    st = occ_ir_parse_text((const char*)in->data, in->size, &mod);
    if (st != OCC_SUCCESS) return st;
    (void)occ_ir_pass_fuse_fma_mod(&mod);
    st = occ_ir_format_text(&mod, &text, &text_sz);
    if (st != OCC_SUCCESS) return st;
    out->data = (uint8_t*)text;
    out->size = text_sz;
    strncpy(out->format_tag, "occ.ir.v1", sizeof(out->format_tag) - 1);
    return OCC_SUCCESS;
}

static occ_status_t builtin_lower_pir(const occ_ir_buffer_t* in, occ_ir_buffer_t* out, void* ud) {
    occ_ir_module_t mod;
    uint8_t* bytes = NULL;
    size_t sz = 0;
    occ_status_t st;
    (void)ud;
    if (!in || !out || !in->data) return OCC_ERROR_INVALID_ARG;
    st = occ_ir_parse_text((const char*)in->data, in->size, &mod);
    if (st != OCC_SUCCESS) return st;
    st = occ_pir_encode(&mod, &bytes, &sz);
    if (st != OCC_SUCCESS) return st;
    out->data = bytes;
    out->size = sz;
    strncpy(out->format_tag, "occ.pir.v1", sizeof(out->format_tag) - 1);
    return OCC_SUCCESS;
}

static occ_status_t builtin_emit_mlir(const occ_ir_buffer_t* in, occ_ir_buffer_t* out, void* ud) {
    occ_ir_module_t mod;
    char* text = NULL;
    size_t sz = 0;
    occ_status_t st;
    (void)ud;
    if (!in || !out || !in->data) return OCC_ERROR_INVALID_ARG;
    if (strcmp(in->format_tag, "occ.pir.v1") == 0) {
        st = occ_pir_decode(in->data, in->size, &mod);
    } else {
        st = occ_ir_parse_text((const char*)in->data, in->size, &mod);
    }
    if (st != OCC_SUCCESS) return st;
    st = occ_ir_emit_mlir_text(&mod, &text, &sz);
    if (st != OCC_SUCCESS) return st;
    out->data = (uint8_t*)text;
    out->size = sz;
    strncpy(out->format_tag, "occ.stablehlo.v1", sizeof(out->format_tag) - 1);
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_pipeline_create(occ_pipeline_handle* out_pipeline) {
    struct occ_pipeline_t* p;
    if (!out_pipeline) return OCC_ERROR_INVALID_ARG;
    p = (struct occ_pipeline_t*)calloc(1, sizeof(*p));
    if (!p) return OCC_ERROR_OUT_OF_MEMORY;
    *out_pipeline = p;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_pipeline_add_pass(occ_pipeline_handle pipeline, const char* name,
                                           occ_pass_fn fn, void* user_data) {
    if (!pipeline || !name || !fn || pipeline->count >= OCC_MAX_PASSES) return OCC_ERROR_INVALID_ARG;
    strncpy(pipeline->passes[pipeline->count].name, name, 63);
    pipeline->passes[pipeline->count].fn = fn;
    pipeline->passes[pipeline->count].user_data = user_data;
    pipeline->count++;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_pipeline_add_builtin(occ_pipeline_handle pipeline, const char* builtin_name) {
    if (!pipeline || !builtin_name) return OCC_ERROR_INVALID_ARG;
    if (strcmp(builtin_name, "ir.validate") == 0) {
        return occ_pipeline_add_pass(pipeline, builtin_name, builtin_validate, NULL);
    }
    if (strcmp(builtin_name, "ir.fuse_fma") == 0) {
        return occ_pipeline_add_pass(pipeline, builtin_name, builtin_fuse_fma, NULL);
    }
    if (strcmp(builtin_name, "ir.lower_pir") == 0) {
        return occ_pipeline_add_pass(pipeline, builtin_name, builtin_lower_pir, NULL);
    }
    if (strcmp(builtin_name, "ir.emit_mlir") == 0) {
        return occ_pipeline_add_pass(pipeline, builtin_name, builtin_emit_mlir, NULL);
    }
    return OCC_ERROR_UNSUPPORTED;
}

OCC_API occ_status_t occ_pipeline_run(occ_pipeline_handle pipeline, const occ_ir_buffer_t* input,
                                      occ_ir_buffer_t* output) {
    occ_ir_buffer_t cur;
    uint32_t i;

    if (!pipeline || !input || !output || !input->data) return OCC_ERROR_INVALID_ARG;
    memset(output, 0, sizeof(*output));
    memset(&cur, 0, sizeof(cur));

    cur.data = (uint8_t*)malloc(input->size + 1);
    if (!cur.data) return OCC_ERROR_OUT_OF_MEMORY;
    memcpy(cur.data, input->data, input->size);
    cur.data[input->size] = '\0';
    cur.size = input->size;
    strncpy(cur.format_tag, input->format_tag, sizeof(cur.format_tag) - 1);

    for (i = 0; i < pipeline->count; ++i) {
        occ_ir_buffer_t next;
        occ_status_t st;
        memset(&next, 0, sizeof(next));
        st = pipeline->passes[i].fn(&cur, &next, pipeline->passes[i].user_data);
        occ_ir_buffer_free(&cur);
        if (st != OCC_SUCCESS) {
            occ_ir_buffer_free(&next);
            return st;
        }
        cur = next;
    }

    *output = cur;
    return OCC_SUCCESS;
}

OCC_API void occ_pipeline_destroy(occ_pipeline_handle pipeline) {
    free(pipeline);
}

OCC_API void occ_ir_buffer_free(occ_ir_buffer_t* buf) {
    if (!buf) return;
    free(buf->data);
    buf->data = NULL;
    buf->size = 0;
    buf->format_tag[0] = '\0';
}

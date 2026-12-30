#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include "occ/occ_ext.h"
#include "dynlib.h"
#include "manifest_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OCC_MAX_PROVIDERS 32
#define OCC_MAX_DEVICES   128

typedef struct occ_loaded_provider_t {
    occ_manifest_t manifest;
    occ_dynlib_handle lib;
    const occ_plugin_vtable_t* vtable;
    uint32_t device_count;
} occ_loaded_provider_t;

typedef struct occ_device_entry_t {
    occ_loaded_provider_t* provider;
    uint32_t local_index;
} occ_device_entry_t;

typedef struct occ_device_t {
    const occ_plugin_vtable_t* vtable;
    occ_loaded_provider_t* provider;
    occ_device_handle inner;
    uint32_t global_index;
} occ_device_t;

typedef struct occ_stream_t {
    const occ_plugin_vtable_t* vtable;
    occ_stream_handle inner;
    occ_device_handle owner_device;
} occ_stream_t;

typedef struct occ_module_t {
    const occ_plugin_vtable_t* vtable;
    occ_module_handle inner;
} occ_module_t;

typedef struct occ_kernel_t {
    const occ_plugin_vtable_t* vtable;
    occ_kernel_handle inner;
} occ_kernel_t;

static occ_loaded_provider_t g_providers[OCC_MAX_PROVIDERS];
static uint32_t g_provider_count = 0;

static occ_device_entry_t g_devices[OCC_MAX_DEVICES];
static uint32_t g_device_count = 0;

static int g_initialized = 0;

static const uint32_t g_loader_supported_ext_types[] = {
    OCC_EXT_TYPE_STREAM_PRIORITY,
    OCC_EXT_TYPE_PAYLOAD_HINT,
};

static int provider_exists(const char* provider_id) {
    uint32_t i;
    for (i = 0; i < g_provider_count; ++i) {
        if (strcmp(g_providers[i].manifest.provider_id, provider_id) == 0) {
            return 1;
        }
    }
    return 0;
}

typedef struct scan_ctx_t {
    const occ_ext_header_t* init_p_next;
    int saw_required_unsupported;
} scan_ctx_t;

static void on_manifest_found(const char* full_path, void* user_data) {
    scan_ctx_t* ctx = (scan_ctx_t*)user_data;
    occ_manifest_t m;
    occ_dynlib_handle lib;
    occ_plugin_bind_fn bind_fn;
    const occ_plugin_vtable_t* vtable = NULL;
    occ_status_t st;
    uint32_t dev_count;

    if (g_provider_count >= OCC_MAX_PROVIDERS) return;
    if (occ_manifest_parse_file(full_path, &m) != 0) return;
    if (m.abi_version != OCC_PLUGIN_ABI_VERSION) return;
    if (provider_exists(m.provider_id)) return;

    lib = occ_dynlib_open(m.library_path);
    if (!lib) return;

    bind_fn = (occ_plugin_bind_fn)occ_dynlib_symbol(lib, "occ_plugin_bind");
    if (!bind_fn) {
        occ_dynlib_close(lib);
        return;
    }

    st = bind_fn(OCC_PLUGIN_ABI_VERSION, ctx->init_p_next, &vtable);
    if (st == OCC_ERROR_UNSUPPORTED) {
        ctx->saw_required_unsupported = 1;
        occ_dynlib_close(lib);
        return;
    }
    if (st != OCC_SUCCESS || !vtable || vtable->abi_version != OCC_PLUGIN_ABI_VERSION) {
        occ_dynlib_close(lib);
        return;
    }
    if (!vtable->device_create || !vtable->device_destroy ||
        !vtable->stream_create || !vtable->stream_synchronize || !vtable->stream_destroy ||
        !vtable->malloc_dev || !vtable->free_dev ||
        !vtable->memcpy_h2d_async || !vtable->memcpy_d2h_async ||
        !vtable->module_load_payload || !vtable->kernel_get || !vtable->launch_kernel) {
        occ_dynlib_close(lib);
        return;
    }

    dev_count = vtable->get_device_count ? vtable->get_device_count() : m.device_count_hint;
    if (dev_count == 0) {
        occ_dynlib_close(lib);
        return;
    }

    g_providers[g_provider_count].manifest = m;
    g_providers[g_provider_count].lib = lib;
    g_providers[g_provider_count].vtable = vtable;
    g_providers[g_provider_count].device_count = dev_count;
    g_provider_count++;
}

static void scan_dir_list(const char* env_dirs, scan_ctx_t* ctx) {
    char sep;
    char* copy;
    char* start;
    if (!env_dirs || !env_dirs[0]) return;
#ifdef _WIN32
    sep = ';';
#else
    sep = ':';
#endif
    copy = occ_strdup_safe(env_dirs);
    if (!copy) return;
    start = copy;
    while (*start) {
        char* end = strchr(start, sep);
        if (end) *end = '\0';
        if (*start) {
            occ_dir_scan_json(start, on_manifest_found, ctx);
        }
        if (!end) break;
        start = end + 1;
    }
    free(copy);
}

static int compare_providers(const void* a, const void* b) {
    const occ_loaded_provider_t* pa = (const occ_loaded_provider_t*)a;
    const occ_loaded_provider_t* pb = (const occ_loaded_provider_t*)b;
    if (pa->manifest.priority != pb->manifest.priority) {
        return (pb->manifest.priority > pa->manifest.priority) ? 1 : -1;
    }
    return strcmp(pa->manifest.provider_id, pb->manifest.provider_id);
}

static void clear_providers(void) {
    uint32_t i;
    for (i = 0; i < g_provider_count; ++i) {
        if (g_providers[i].lib) {
            occ_dynlib_close(g_providers[i].lib);
        }
    }
    memset(g_providers, 0, sizeof(g_providers));
    memset(g_devices, 0, sizeof(g_devices));
    g_provider_count = 0;
    g_device_count = 0;
    g_initialized = 0;
}

OCC_API occ_status_t occ_init(const occ_ext_header_t* p_next, uint32_t* device_count) {
    scan_ctx_t ctx;
    const char* env_dirs;
    char loader_dir[1024];
    char sibling_manifests[1024];
    uint32_t i, j;

    if (!device_count) return OCC_ERROR_INVALID_ARG;
    *device_count = 0;

    if (p_next) {
        occ_status_t vst = occ_validate_ext_chain(
            p_next,
            g_loader_supported_ext_types,
            sizeof(g_loader_supported_ext_types) / sizeof(g_loader_supported_ext_types[0]));
        if (vst != OCC_SUCCESS) return vst;
    }

    if (g_initialized) {
        *device_count = g_device_count;
        return OCC_SUCCESS;
    }

    clear_providers();
    ctx.init_p_next = p_next;
    ctx.saw_required_unsupported = 0;

    /* 1. Explicit OCC_MANIFEST_DIRS */
    env_dirs = getenv("OCC_MANIFEST_DIRS");
    if (env_dirs && env_dirs[0]) {
        scan_dir_list(env_dirs, &ctx);
    }

    /* 2. Sibling <loader_dir>/manifests */
    if (occ_path_loader_dir(loader_dir, sizeof(loader_dir)) == 0) {
        if (occ_path_join_resolve(loader_dir, "manifests", sibling_manifests, sizeof(sibling_manifests)) == 0) {
            occ_dir_scan_json(sibling_manifests, on_manifest_found, &ctx);
        }
    }

    /* 3. Standard user/system directories */
#ifdef _WIN32
    {
        const char* local_app = getenv("LOCALAPPDATA");
        const char* prog_data = getenv("PROGRAMDATA");
        char dir_buf[1024];
        if (local_app && occ_path_join_resolve(local_app, "opencompute-core/manifests", dir_buf, sizeof(dir_buf)) == 0) {
            occ_dir_scan_json(dir_buf, on_manifest_found, &ctx);
        }
        if (prog_data && occ_path_join_resolve(prog_data, "opencompute-core/manifests", dir_buf, sizeof(dir_buf)) == 0) {
            occ_dir_scan_json(dir_buf, on_manifest_found, &ctx);
        }
    }
#else
    {
        const char* xdg = getenv("XDG_CONFIG_HOME");
        const char* home = getenv("HOME");
        char dir_buf[1024];
        if (xdg && occ_path_join_resolve(xdg, "opencompute-core/manifests", dir_buf, sizeof(dir_buf)) == 0) {
            occ_dir_scan_json(dir_buf, on_manifest_found, &ctx);
        } else if (home && occ_path_join_resolve(home, ".config/opencompute-core/manifests", dir_buf, sizeof(dir_buf)) == 0) {
            occ_dir_scan_json(dir_buf, on_manifest_found, &ctx);
        }
        occ_dir_scan_json("/etc/opencompute-core/manifests", on_manifest_found, &ctx);
    }
#endif

    if (g_provider_count == 0) {
        return ctx.saw_required_unsupported ? OCC_ERROR_UNSUPPORTED : OCC_ERROR_UNSUPPORTED;
    }

    qsort(g_providers, g_provider_count, sizeof(g_providers[0]), compare_providers);

    for (i = 0; i < g_provider_count; ++i) {
        for (j = 0; j < g_providers[i].device_count && g_device_count < OCC_MAX_DEVICES; ++j) {
            g_devices[g_device_count].provider = &g_providers[i];
            g_devices[g_device_count].local_index = j;
            g_device_count++;
        }
    }

    g_initialized = 1;
    *device_count = g_device_count;
    return OCC_SUCCESS;
}

OCC_API void occ_shutdown(void) {
    clear_providers();
}

OCC_API const char* occ_status_string(occ_status_t status) {
    switch (status) {
        case OCC_SUCCESS:                    return "OCC_SUCCESS";
        case OCC_ERROR_INVALID_ARG:          return "OCC_ERROR_INVALID_ARG";
        case OCC_ERROR_OUT_OF_MEMORY:        return "OCC_ERROR_OUT_OF_MEMORY";
        case OCC_ERROR_DEVICE_LOST:          return "OCC_ERROR_DEVICE_LOST";
        case OCC_ERROR_UNSUPPORTED:          return "OCC_ERROR_UNSUPPORTED";
        case OCC_ERROR_INCOMPATIBLE_PAYLOAD: return "OCC_ERROR_INCOMPATIBLE_PAYLOAD";
        default:                             return "OCC_ERROR_UNKNOWN";
    }
}

OCC_API occ_status_t occ_device_get_info(uint32_t index, occ_device_info_t* out_info) {
    occ_loaded_provider_t* p;
    if (!g_initialized || !out_info || index >= g_device_count) return OCC_ERROR_INVALID_ARG;
    memset(out_info, 0, sizeof(*out_info));
    p = g_devices[index].provider;
    strncpy(out_info->provider_id, p->manifest.provider_id, sizeof(out_info->provider_id) - 1);
    if (p->vtable->implementation_tag) {
        strncpy(out_info->implementation_tag, p->vtable->implementation_tag,
                sizeof(out_info->implementation_tag) - 1);
    }
    out_info->abi_version = p->vtable->abi_version;
    out_info->max_block_threads = 1024;
    out_info->max_shared_mem_bytes = 49152;
    out_info->local_device_index = g_devices[index].local_index;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_query_extension(uint32_t device_index, const char* ext_name, uint32_t* out_version) {
    occ_loaded_provider_t* p;
    if (!g_initialized || !ext_name || !out_version || device_index >= g_device_count) {
        return OCC_ERROR_INVALID_ARG;
    }
    p = g_devices[device_index].provider;
    if (!p->vtable->query_extension) {
        *out_version = 0;
        return OCC_ERROR_UNSUPPORTED;
    }
    *out_version = p->vtable->query_extension(ext_name);
    return (*out_version > 0) ? OCC_SUCCESS : OCC_ERROR_UNSUPPORTED;
}

OCC_API void* occ_get_proc_address(const char* symbol_name) {
    uint32_t i;
    if (!g_initialized || !symbol_name) return NULL;
    for (i = 0; i < g_provider_count; ++i) {
        if (g_providers[i].vtable->get_proc_address) {
            void* fn = g_providers[i].vtable->get_proc_address(symbol_name);
            if (fn) return fn;
        }
    }
    return NULL;
}

OCC_API occ_status_t occ_device_create(uint32_t index, occ_device_handle* out_device) {
    occ_loaded_provider_t* p;
    occ_device_handle inner = NULL;
    occ_status_t st;
    occ_device_t* dev;

    if (!g_initialized || !out_device || index >= g_device_count) return OCC_ERROR_INVALID_ARG;
    p = g_devices[index].provider;
    st = p->vtable->device_create(g_devices[index].local_index, &inner);
    if (st != OCC_SUCCESS) return st;

    dev = (occ_device_t*)calloc(1, sizeof(*dev));
    if (!dev) {
        p->vtable->device_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    dev->vtable = p->vtable;
    dev->provider = p;
    dev->inner = inner;
    dev->global_index = index;
    *out_device = dev;
    return OCC_SUCCESS;
}

OCC_API void occ_device_destroy(occ_device_handle device) {
    if (!device) return;
    if (device->vtable && device->vtable->device_destroy) {
        device->vtable->device_destroy(device->inner);
    }
    free(device);
}

OCC_API occ_status_t occ_stream_create(occ_device_handle device, occ_stream_handle* out_stream) {
    occ_stream_handle inner = NULL;
    occ_status_t st;
    occ_stream_t* s;

    if (!device || !out_stream) return OCC_ERROR_INVALID_ARG;
    st = device->vtable->stream_create(device->inner, &inner);
    if (st != OCC_SUCCESS) return st;

    s = (occ_stream_t*)calloc(1, sizeof(*s));
    if (!s) {
        device->vtable->stream_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    s->vtable = device->vtable;
    s->inner = inner;
    s->owner_device = device;
    *out_stream = s;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_stream_synchronize(occ_stream_handle stream) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->stream_synchronize(stream->inner);
}

OCC_API void occ_stream_destroy(occ_stream_handle stream) {
    if (!stream) return;
    if (stream->vtable && stream->vtable->stream_destroy) {
        stream->vtable->stream_destroy(stream->inner);
    }
    free(stream);
}

OCC_API occ_status_t occ_malloc(occ_device_handle device, size_t bytes, void** out_ptr) {
    if (!device || !out_ptr || bytes == 0) return OCC_ERROR_INVALID_ARG;
    return device->vtable->malloc_dev(device->inner, bytes, out_ptr);
}

OCC_API occ_status_t occ_free(occ_device_handle device, void* ptr) {
    if (!device) return OCC_ERROR_INVALID_ARG;
    if (!ptr) return OCC_SUCCESS;
    return device->vtable->free_dev(device->inner, ptr);
}

OCC_API occ_status_t occ_memcpy_h2d_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream || (bytes > 0 && (!dst || !src))) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->memcpy_h2d_async(stream->inner, dst, src, bytes);
}

OCC_API occ_status_t occ_memcpy_d2h_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream || (bytes > 0 && (!dst || !src))) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->memcpy_d2h_async(stream->inner, dst, src, bytes);
}

OCC_API occ_status_t occ_module_load_payload(occ_device_handle device, const occ_payload_desc_t* payload,
                                             occ_module_handle* out_module) {
    occ_module_handle inner = NULL;
    occ_status_t st;
    occ_module_t* mod;

    if (!device || !payload || !payload->format_tag || !out_module) return OCC_ERROR_INVALID_ARG;
    if (payload->p_next) {
        occ_status_t vst = occ_validate_ext_chain(
            payload->p_next,
            g_loader_supported_ext_types,
            sizeof(g_loader_supported_ext_types) / sizeof(g_loader_supported_ext_types[0]));
        if (vst != OCC_SUCCESS) return vst;
    }

    st = device->vtable->module_load_payload(device->inner, payload, &inner);
    if (st != OCC_SUCCESS) return st;

    mod = (occ_module_t*)calloc(1, sizeof(*mod));
    if (!mod) {
        if (device->vtable->module_destroy) device->vtable->module_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    mod->vtable = device->vtable;
    mod->inner = inner;
    *out_module = mod;
    return OCC_SUCCESS;
}

OCC_API void occ_module_destroy(occ_module_handle module) {
    if (!module) return;
    if (module->vtable && module->vtable->module_destroy) {
        module->vtable->module_destroy(module->inner);
    }
    free(module);
}

OCC_API occ_status_t occ_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel) {
    occ_kernel_handle inner = NULL;
    occ_status_t st;
    occ_kernel_t* k;

    if (!module || !name || !name[0] || !out_kernel) return OCC_ERROR_INVALID_ARG;
    st = module->vtable->kernel_get(module->inner, name, &inner);
    if (st != OCC_SUCCESS) return st;

    k = (occ_kernel_t*)calloc(1, sizeof(*k));
    if (!k) {
        if (module->vtable->kernel_destroy) module->vtable->kernel_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    k->vtable = module->vtable;
    k->inner = inner;
    *out_kernel = k;
    return OCC_SUCCESS;
}

OCC_API void occ_kernel_destroy(occ_kernel_handle kernel) {
    if (!kernel) return;
    if (kernel->vtable && kernel->vtable->kernel_destroy) {
        kernel->vtable->kernel_destroy(kernel->inner);
    }
    free(kernel);
}

OCC_API occ_status_t occ_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                                       occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    if (!stream || !kernel) return OCC_ERROR_INVALID_ARG;
    if (cfg.grid_x == 0 || cfg.grid_y == 0 || cfg.grid_z == 0 ||
        cfg.block_x == 0 || cfg.block_y == 0 || cfg.block_z == 0) {
        return OCC_ERROR_INVALID_ARG;
    }
    if (cfg.p_next) {
        occ_status_t vst = occ_validate_ext_chain(
            cfg.p_next,
            g_loader_supported_ext_types,
            sizeof(g_loader_supported_ext_types) / sizeof(g_loader_supported_ext_types[0]));
        if (vst != OCC_SUCCESS) return vst;
    }
    if (stream->vtable != kernel->vtable) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->launch_kernel(stream->inner, kernel->inner, cfg, kernel_args, arg_count);
}

OCC_API occ_status_t occ_acquire_table(occ_device_handle device, const char* table_name,
                                       uint32_t min_version, const occ_ext_header_t* p_next,
                                       void** out_table_struct) {
    occ_table_request_t req;
    if (!device || !table_name || !out_table_struct) return OCC_ERROR_INVALID_ARG;
    if (!device->vtable->acquire_table) return OCC_ERROR_UNSUPPORTED;
    req.table_name = table_name;
    req.min_version = min_version;
    req.p_next = p_next;
    return device->vtable->acquire_table(device->inner, &req, out_table_struct);
}

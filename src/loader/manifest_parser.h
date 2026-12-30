#ifndef OCC_MANIFEST_PARSER_H
#define OCC_MANIFEST_PARSER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_MANIFEST_MAX_FORMATS 16
#define OCC_MANIFEST_MAX_EXTS    16
#define OCC_MANIFEST_MAX_TABLES  16

typedef struct occ_manifest_t {
    char schema_version[32];
    char provider_id[128];
    char display_name[256];
    uint32_t abi_version;
    char library_path[1024];
    int32_t priority;
    uint32_t device_count_hint;
    char payload_formats[OCC_MANIFEST_MAX_FORMATS][64];
    uint32_t payload_format_count;
    char extensions[OCC_MANIFEST_MAX_EXTS][64];
    uint32_t extension_count;
    char tables[OCC_MANIFEST_MAX_TABLES][64];
    uint32_t table_count;
} occ_manifest_t;

/* Parses a provider manifest JSON file and resolves relative library_path. Returns 0 on success. */
int occ_manifest_parse_file(const char* file_path, occ_manifest_t* out_manifest);

#ifdef __cplusplus
}
#endif
#endif /* OCC_MANIFEST_PARSER_H */

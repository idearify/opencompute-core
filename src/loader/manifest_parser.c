#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "manifest_parser.h"
#include "dynlib.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct json_cursor_t {
    const char* s;
    const char* end;
} json_cursor_t;

static void skip_ws(json_cursor_t* c) {
    while (c->s < c->end && isspace((unsigned char)*c->s)) {
        c->s++;
    }
}

static int parse_string(json_cursor_t* c, char* out, size_t out_cap) {
    size_t n = 0;
    skip_ws(c);
    if (c->s >= c->end || *c->s != '"') return -1;
    c->s++;
    while (c->s < c->end) {
        char ch = *c->s++;
        if (ch == '"') {
            if (out && out_cap > 0) {
                out[(n < out_cap) ? n : (out_cap - 1)] = '\0';
            }
            return 0;
        }
        if (ch == '\\') {
            if (c->s >= c->end) return -1;
            ch = *c->s++;
            switch (ch) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                default:   break;
            }
        }
        if (out && n + 1 < out_cap) {
            out[n++] = ch;
        }
    }
    return -1;
}

static int parse_int64(json_cursor_t* c, int64_t* out) {
    char* endptr = NULL;
    long long v;
    skip_ws(c);
    if (c->s >= c->end) return -1;
    v = strtoll(c->s, &endptr, 10);
    if (endptr == c->s) return -1;
    c->s = endptr;
    if (out) *out = (int64_t)v;
    return 0;
}

static int skip_value(json_cursor_t* c, int depth) {
    if (depth > 32) return -1;
    skip_ws(c);
    if (c->s >= c->end) return -1;
    if (*c->s == '"') {
        return parse_string(c, NULL, 0);
    }
    if (*c->s == '{') {
        c->s++;
        skip_ws(c);
        if (c->s < c->end && *c->s == '}') { c->s++; return 0; }
        for (;;) {
            if (parse_string(c, NULL, 0) != 0) return -1;
            skip_ws(c);
            if (c->s >= c->end || *c->s != ':') return -1;
            c->s++;
            if (skip_value(c, depth + 1) != 0) return -1;
            skip_ws(c);
            if (c->s >= c->end) return -1;
            if (*c->s == '}') { c->s++; return 0; }
            if (*c->s != ',') return -1;
            c->s++;
        }
    }
    if (*c->s == '[') {
        c->s++;
        skip_ws(c);
        if (c->s < c->end && *c->s == ']') { c->s++; return 0; }
        for (;;) {
            if (skip_value(c, depth + 1) != 0) return -1;
            skip_ws(c);
            if (c->s >= c->end) return -1;
            if (*c->s == ']') { c->s++; return 0; }
            if (*c->s != ',') return -1;
            c->s++;
        }
    }
    if (strncmp(c->s, "true", 4) == 0) { c->s += 4; return 0; }
    if (strncmp(c->s, "false", 5) == 0) { c->s += 5; return 0; }
    if (strncmp(c->s, "null", 4) == 0) { c->s += 4; return 0; }
    {
        char* endptr = NULL;
        (void)strtod(c->s, &endptr);
        if (endptr == c->s) return -1;
        c->s = endptr;
        return 0;
    }
}

static int parse_string_array(json_cursor_t* c, char out[][64], uint32_t max_items, uint32_t* out_count) {
    skip_ws(c);
    if (c->s >= c->end || *c->s != '[') return -1;
    c->s++;
    skip_ws(c);
    if (c->s < c->end && *c->s == ']') { c->s++; return 0; }
    for (;;) {
        char item[64];
        if (parse_string(c, item, sizeof(item)) != 0) return -1;
        if (*out_count < max_items) {
            strncpy(out[*out_count], item, 63);
            out[*out_count][63] = '\0';
            (*out_count)++;
        }
        skip_ws(c);
        if (c->s >= c->end) return -1;
        if (*c->s == ']') { c->s++; return 0; }
        if (*c->s != ',') return -1;
        c->s++;
    }
}

static int parse_named_object_array(json_cursor_t* c, char out[][64], uint32_t max_items, uint32_t* out_count) {
    skip_ws(c);
    if (c->s >= c->end || *c->s != '[') return -1;
    c->s++;
    skip_ws(c);
    if (c->s < c->end && *c->s == ']') { c->s++; return 0; }
    for (;;) {
        skip_ws(c);
        if (c->s >= c->end || *c->s != '{') return -1;
        c->s++;
        skip_ws(c);
        if (c->s < c->end && *c->s == '}') {
            c->s++;
        } else {
            char name_buf[64] = {0};
            for (;;) {
                char key[64];
                if (parse_string(c, key, sizeof(key)) != 0) return -1;
                skip_ws(c);
                if (c->s >= c->end || *c->s != ':') return -1;
                c->s++;
                if (strcmp(key, "name") == 0) {
                    if (parse_string(c, name_buf, sizeof(name_buf)) != 0) return -1;
                } else {
                    if (skip_value(c, 1) != 0) return -1;
                }
                skip_ws(c);
                if (c->s >= c->end) return -1;
                if (*c->s == '}') { c->s++; break; }
                if (*c->s != ',') return -1;
                c->s++;
            }
            if (name_buf[0] && *out_count < max_items) {
                strncpy(out[*out_count], name_buf, 63);
                out[*out_count][63] = '\0';
                (*out_count)++;
            }
        }
        skip_ws(c);
        if (c->s >= c->end) return -1;
        if (*c->s == ']') { c->s++; return 0; }
        if (*c->s != ',') return -1;
        c->s++;
    }
}

static char* read_entire_file(const char* path, size_t* out_len) {
    FILE* f = fopen(path, "rb");
    long sz;
    char* buf;
    size_t got;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f);
    if (sz <= 0 || sz > (1024 * 1024)) { fclose(f); return NULL; }
    rewind(f);
    buf = (char*)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

int occ_manifest_parse_file(const char* file_path, occ_manifest_t* out_manifest) {
    size_t len = 0;
    char* json;
    json_cursor_t c;
    char raw_lib[1024] = {0};
    char manifest_dir[1024] = {0};

    if (!file_path || !out_manifest) return -1;
    memset(out_manifest, 0, sizeof(*out_manifest));
    out_manifest->priority = 100;
    out_manifest->device_count_hint = 1;

    json = read_entire_file(file_path, &len);
    if (!json) return -1;

    c.s = json;
    c.end = json + len;
    skip_ws(&c);
    if (c.s >= c.end || *c.s != '{') { free(json); return -1; }
    c.s++;
    skip_ws(&c);
    if (c.s >= c.end || *c.s == '}') { free(json); return -1; }

    for (;;) {
        char key[64];
        if (parse_string(&c, key, sizeof(key)) != 0) { free(json); return -1; }
        skip_ws(&c);
        if (c.s >= c.end || *c.s != ':') { free(json); return -1; }
        c.s++;

        if (strcmp(key, "schema_version") == 0) {
            if (parse_string(&c, out_manifest->schema_version, sizeof(out_manifest->schema_version)) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "provider_id") == 0) {
            if (parse_string(&c, out_manifest->provider_id, sizeof(out_manifest->provider_id)) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "display_name") == 0) {
            if (parse_string(&c, out_manifest->display_name, sizeof(out_manifest->display_name)) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "library_path") == 0) {
            if (parse_string(&c, raw_lib, sizeof(raw_lib)) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "abi_version") == 0) {
            int64_t v = 0;
            if (parse_int64(&c, &v) != 0 || v < 1) { free(json); return -1; }
            out_manifest->abi_version = (uint32_t)v;
        } else if (strcmp(key, "priority") == 0) {
            int64_t v = 0;
            if (parse_int64(&c, &v) != 0) { free(json); return -1; }
            out_manifest->priority = (int32_t)v;
        } else if (strcmp(key, "device_count_hint") == 0) {
            int64_t v = 0;
            if (parse_int64(&c, &v) != 0 || v < 0) { free(json); return -1; }
            out_manifest->device_count_hint = (uint32_t)v;
        } else if (strcmp(key, "payload_formats") == 0) {
            if (parse_string_array(&c, out_manifest->payload_formats,
                                   OCC_MANIFEST_MAX_FORMATS,
                                   &out_manifest->payload_format_count) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "extensions") == 0) {
            if (parse_named_object_array(&c, out_manifest->extensions,
                                         OCC_MANIFEST_MAX_EXTS,
                                         &out_manifest->extension_count) != 0) {
                free(json); return -1;
            }
        } else if (strcmp(key, "tables") == 0) {
            if (parse_named_object_array(&c, out_manifest->tables,
                                         OCC_MANIFEST_MAX_TABLES,
                                         &out_manifest->table_count) != 0) {
                free(json); return -1;
            }
        } else {
            if (skip_value(&c, 0) != 0) { free(json); return -1; }
        }

        skip_ws(&c);
        if (c.s >= c.end) { free(json); return -1; }
        if (*c.s == '}') { break; }
        if (*c.s != ',') { free(json); return -1; }
        c.s++;
    }

    free(json);

    /* Validate required fields */
    if (!out_manifest->schema_version[0] ||
        !out_manifest->provider_id[0] ||
        out_manifest->abi_version < 1 ||
        !raw_lib[0] ||
        out_manifest->payload_format_count == 0) {
        return -1;
    }

    if (occ_path_dirname(file_path, manifest_dir, sizeof(manifest_dir)) != 0) {
        return -1;
    }
    if (occ_path_join_resolve(manifest_dir, raw_lib, out_manifest->library_path,
                              sizeof(out_manifest->library_path)) != 0) {
        return -1;
    }
    return 0;
}

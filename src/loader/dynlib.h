#ifndef OCC_DYNLIB_H
#define OCC_DYNLIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void* occ_dynlib_handle;

occ_dynlib_handle occ_dynlib_open(const char* path);
void*             occ_dynlib_symbol(occ_dynlib_handle lib, const char* symbol_name);
void              occ_dynlib_close(occ_dynlib_handle lib);

/* Returns directory containing the loader shared library (or executable fallback). */
int occ_path_loader_dir(char* out_buf, size_t buf_size);

/* Joins dir + '/' + rel (or copies rel if already absolute). */
int occ_path_join_resolve(const char* base_dir, const char* path, char* out_buf, size_t buf_size);

/* Extracts directory portion of a file path. */
int occ_path_dirname(const char* file_path, char* out_buf, size_t buf_size);

/* Lists all *.json files in dir_path; invokes callback(full_path, user_data). */
typedef void (*occ_dir_file_cb)(const char* full_path, void* user_data);
void occ_dir_scan_json(const char* dir_path, occ_dir_file_cb cb, void* user_data);

/* Returns heap-allocated copy of string. */
char* occ_strdup_safe(const char* s);

#ifdef __cplusplus
}
#endif
#endif /* OCC_DYNLIB_H */

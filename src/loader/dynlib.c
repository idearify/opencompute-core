#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "dynlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <dirent.h>
  #include <dlfcn.h>
  #include <limits.h>
#endif

char* occ_strdup_safe(const char* s) {
    size_t len;
    char* copy;
    if (!s) return NULL;
    len = strlen(s);
    copy = (char*)malloc(len + 1);
    if (!copy) return NULL;
    memcpy(copy, s, len + 1);
    return copy;
}

occ_dynlib_handle occ_dynlib_open(const char* path) {
    if (!path || !path[0]) return NULL;
#ifdef _WIN32
    return (occ_dynlib_handle)LoadLibraryA(path);
#else
    return (occ_dynlib_handle)dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

void* occ_dynlib_symbol(occ_dynlib_handle lib, const char* symbol_name) {
    if (!lib || !symbol_name) return NULL;
#ifdef _WIN32
    return (void*)GetProcAddress((HMODULE)lib, symbol_name);
#else
    return dlsym(lib, symbol_name);
#endif
}

void occ_dynlib_close(occ_dynlib_handle lib) {
    if (!lib) return;
#ifdef _WIN32
    FreeLibrary((HMODULE)lib);
#else
    dlclose(lib);
#endif
}

static int is_absolute_path(const char* p) {
    if (!p || !p[0]) return 0;
#ifdef _WIN32
    if ((p[0] == '\\' && p[1] == '\\') || (p[0] == '/' && p[1] == '/')) return 1;
    if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':') return 1;
    return 0;
#else
    return p[0] == '/';
#endif
}

int occ_path_dirname(const char* file_path, char* out_buf, size_t buf_size) {
    const char* last_sep = NULL;
    const char* p;
    size_t len;
    if (!file_path || !out_buf || buf_size == 0) return -1;
    for (p = file_path; *p; ++p) {
        if (*p == '/' || *p == '\\') last_sep = p;
    }
    if (!last_sep) {
        if (buf_size < 2) return -1;
        out_buf[0] = '.';
        out_buf[1] = '\0';
        return 0;
    }
    len = (size_t)(last_sep - file_path);
    if (len == 0) len = 1;
    if (len + 1 > buf_size) return -1;
    memcpy(out_buf, file_path, len);
    out_buf[len] = '\0';
    return 0;
}

int occ_path_join_resolve(const char* base_dir, const char* path, char* out_buf, size_t buf_size) {
    size_t base_len;
    size_t path_len;
    int need_sep = 1;
    if (!path || !out_buf || buf_size == 0) return -1;
    if (is_absolute_path(path) || !base_dir || !base_dir[0]) {
        path_len = strlen(path);
        if (path_len + 1 > buf_size) return -1;
        memcpy(out_buf, path, path_len + 1);
        return 0;
    }
    base_len = strlen(base_dir);
    path_len = strlen(path);
    if (base_len > 0 && (base_dir[base_len - 1] == '/' || base_dir[base_len - 1] == '\\')) {
        need_sep = 0;
    }
    if (base_len + (size_t)need_sep + path_len + 1 > buf_size) return -1;
    memcpy(out_buf, base_dir, base_len);
    if (need_sep) {
        out_buf[base_len] = '/';
        memcpy(out_buf + base_len + 1, path, path_len + 1);
    } else {
        memcpy(out_buf + base_len, path, path_len + 1);
    }
    return 0;
}

static void occ_anchor_symbol(void) {}

int occ_path_loader_dir(char* out_buf, size_t buf_size) {
    if (!out_buf || buf_size == 0) return -1;
#ifdef _WIN32
    HMODULE hm = NULL;
    char full[1024];
    DWORD n;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&occ_anchor_symbol, &hm)) {
        return -1;
    }
    n = GetModuleFileNameA(hm, full, (DWORD)sizeof(full));
    if (n == 0 || n >= sizeof(full)) return -1;
    return occ_path_dirname(full, out_buf, buf_size);
#else
    Dl_info info;
    if (dladdr((void*)&occ_anchor_symbol, &info) && info.dli_fname) {
        return occ_path_dirname(info.dli_fname, out_buf, buf_size);
    }
    return -1;
#endif
}

static int has_json_ext(const char* name) {
    size_t len = strlen(name);
    if (len < 6) return 0;
    name += (len - 5);
    return (name[0] == '.' &&
            (name[1] == 'j' || name[1] == 'J') &&
            (name[2] == 's' || name[2] == 'S') &&
            (name[3] == 'o' || name[3] == 'O') &&
            (name[4] == 'n' || name[4] == 'N'));
}

void occ_dir_scan_json(const char* dir_path, occ_dir_file_cb cb, void* user_data) {
    if (!dir_path || !dir_path[0] || !cb) return;
#ifdef _WIN32
    char pattern[1024];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    if (snprintf(pattern, sizeof(pattern), "%s/*.json", dir_path) >= (int)sizeof(pattern)) return;
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && has_json_ext(fd.cFileName)) {
            char full[1024];
            if (occ_path_join_resolve(dir_path, fd.cFileName, full, sizeof(full)) == 0) {
                cb(full, user_data);
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* dir = opendir(dir_path);
    struct dirent* ent;
    if (!dir) return;
    while ((ent = readdir(dir)) != NULL) {
        if (has_json_ext(ent->d_name)) {
            char full[1024];
            if (occ_path_join_resolve(dir_path, ent->d_name, full, sizeof(full)) == 0) {
                cb(full, user_data);
            }
        }
    }
    closedir(dir);
#endif
}

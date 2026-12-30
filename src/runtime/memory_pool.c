#include "occ/occ_ext.h"
#include <stdlib.h>

typedef struct pool_block_t {
    void* ptr;
    size_t size;
    int in_use;
    struct pool_block_t* next;
} pool_block_t;

struct occ_pool_t {
    occ_device_handle device;
    pool_block_t* blocks;
    occ_pool_stats_t stats;
};

OCC_API occ_status_t occ_pool_create(occ_device_handle device, occ_pool_handle* out_pool) {
    struct occ_pool_t* pool;
    if (!device || !out_pool) return OCC_ERROR_INVALID_ARG;
    pool = (struct occ_pool_t*)calloc(1, sizeof(*pool));
    if (!pool) return OCC_ERROR_OUT_OF_MEMORY;
    pool->device = device;
    *out_pool = pool;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_pool_alloc(occ_pool_handle pool, size_t bytes, void** out_ptr) {
    pool_block_t* cur;
    pool_block_t* best = NULL;
    void* ptr = NULL;
    occ_status_t st;

    if (!pool || !out_ptr || bytes == 0) return OCC_ERROR_INVALID_ARG;
    pool->stats.alloc_requests++;

    for (cur = pool->blocks; cur != NULL; cur = cur->next) {
        if (!cur->in_use && cur->size >= bytes) {
            if (!best || cur->size < best->size) {
                best = cur;
            }
        }
    }

    if (best) {
        best->in_use = 1;
        pool->stats.pool_hits++;
        pool->stats.cached_bytes -= best->size;
        pool->stats.active_bytes += best->size;
        if (pool->stats.active_bytes > pool->stats.peak_bytes) {
            pool->stats.peak_bytes = pool->stats.active_bytes;
        }
        *out_ptr = best->ptr;
        return OCC_SUCCESS;
    }

    st = occ_malloc(pool->device, bytes, &ptr);
    if (st != OCC_SUCCESS) return st;

    cur = (pool_block_t*)calloc(1, sizeof(*cur));
    if (!cur) {
        (void)occ_free(pool->device, ptr);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    cur->ptr = ptr;
    cur->size = bytes;
    cur->in_use = 1;
    cur->next = pool->blocks;
    pool->blocks = cur;

    pool->stats.pool_misses++;
    pool->stats.active_bytes += bytes;
    if (pool->stats.active_bytes > pool->stats.peak_bytes) {
        pool->stats.peak_bytes = pool->stats.active_bytes;
    }
    *out_ptr = ptr;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_pool_free(occ_pool_handle pool, void* ptr) {
    pool_block_t* cur;
    if (!pool) return OCC_ERROR_INVALID_ARG;
    if (!ptr) return OCC_SUCCESS;
    for (cur = pool->blocks; cur != NULL; cur = cur->next) {
        if (cur->ptr == ptr && cur->in_use) {
            cur->in_use = 0;
            pool->stats.active_bytes -= cur->size;
            pool->stats.cached_bytes += cur->size;
            return OCC_SUCCESS;
        }
    }
    return OCC_ERROR_INVALID_ARG;
}

OCC_API occ_status_t occ_pool_get_stats(occ_pool_handle pool, occ_pool_stats_t* out_stats) {
    if (!pool || !out_stats) return OCC_ERROR_INVALID_ARG;
    *out_stats = pool->stats;
    return OCC_SUCCESS;
}

OCC_API void occ_pool_destroy(occ_pool_handle pool) {
    pool_block_t* cur;
    if (!pool) return;
    cur = pool->blocks;
    while (cur) {
        pool_block_t* next = cur->next;
        (void)occ_free(pool->device, cur->ptr);
        free(cur);
        cur = next;
    }
    free(pool);
}

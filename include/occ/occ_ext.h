#ifndef OCC_EXT_H
#define OCC_EXT_H

#include "occ.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Registered extension struct_type identifiers */
#define OCC_EXT_TYPE_STREAM_PRIORITY   0x00010001u
#define OCC_EXT_TYPE_PAYLOAD_HINT      0x00010002u
#define OCC_EXT_TYPE_FP8_SCALING       0x00010003u /* RFC-0001 */
#define OCC_EXT_TYPE_ASYNC_DMA         0x00010004u /* RFC-0002 */
#define OCC_EXT_TYPE_COLLECTIVE_CONFIG 0x00010005u /* RFC-0003 */

#define OCC_EXT_CHAIN_MAX_DEPTH 64u

typedef struct occ_ext_stream_priority_t {
    occ_ext_header_t header;
    int32_t priority;                   /* Negative = higher priority, 0 = default */
} occ_ext_stream_priority_t;

typedef struct occ_ext_payload_hint_t {
    occ_ext_header_t header;
    uint32_t optimization_level;        /* 0..3 */
    uint32_t allow_fallback;            /* Non-zero allows lowering fallback */
} occ_ext_payload_hint_t;

typedef struct occ_ext_fp8_scaling_t {
    occ_ext_header_t header;
    uint32_t element_format;            /* 0 = FP8_E4M3, 1 = FP8_E5M2, 2 = FP4_E2M1 */
    uint32_t block_size;
    float global_scale;
} occ_ext_fp8_scaling_t;

typedef struct occ_ext_async_dma_t {
    occ_ext_header_t header;
    uint32_t tile_rank;
    uint32_t prefetch_depth;
    uint32_t use_barrier;
} occ_ext_async_dma_t;

typedef struct occ_ext_collective_config_t {
    occ_ext_header_t header;
    uint32_t world_size;
    uint32_t rank;
    uint32_t algorithm_hint;            /* 0 = auto, 1 = ring, 2 = tree */
} occ_ext_collective_config_t;

/* Extension chain validation helper */
OCC_API occ_status_t occ_validate_ext_chain(const occ_ext_header_t* p_next,
                                            const uint32_t* supported_types,
                                            size_t supported_count);

/* Standard library table: "math.linalg.v1" */
typedef struct occ_math_linalg_v1_t {
    uint32_t table_version;             /* 1 */
    occ_status_t (*axpy_f32)(occ_stream_handle stream, size_t n, float alpha,
                             const float* x, float* y);
    occ_status_t (*gemm_f32)(occ_stream_handle stream, size_t m, size_t n, size_t k,
                             float alpha, const float* a, const float* b,
                             float beta, float* c);
    occ_status_t (*dot_f32)(occ_stream_handle stream, size_t n,
                            const float* x, const float* y, float* out_scalar);
} occ_math_linalg_v1_t;

/* Standard library table: "comm.collective.v1" */
typedef struct occ_comm_collective_v1_t {
    uint32_t table_version;             /* 1 */
    occ_status_t (*allreduce_f32)(occ_stream_handle stream, size_t count,
                                  const float* send_buf, float* recv_buf,
                                  uint32_t rank_count);
} occ_comm_collective_v1_t;

/* Runtime Events */
typedef struct occ_event_t* occ_event_handle;

OCC_API occ_status_t occ_event_create(occ_device_handle device, occ_event_handle* out_event);
OCC_API occ_status_t occ_event_record(occ_event_handle event, occ_stream_handle stream);
OCC_API occ_status_t occ_event_synchronize(occ_event_handle event);
OCC_API occ_status_t occ_event_elapsed_ms(occ_event_handle start_event, occ_event_handle end_event,
                                          double* out_ms);
OCC_API void         occ_event_destroy(occ_event_handle event);

/* Runtime Memory Pool */
typedef struct occ_pool_t* occ_pool_handle;

typedef struct occ_pool_stats_t {
    size_t alloc_requests;
    size_t pool_hits;
    size_t pool_misses;
    size_t active_bytes;
    size_t cached_bytes;
    size_t peak_bytes;
} occ_pool_stats_t;

OCC_API occ_status_t occ_pool_create(occ_device_handle device, occ_pool_handle* out_pool);
OCC_API occ_status_t occ_pool_alloc(occ_pool_handle pool, size_t bytes, void** out_ptr);
OCC_API occ_status_t occ_pool_free(occ_pool_handle pool, void* ptr);
OCC_API occ_status_t occ_pool_get_stats(occ_pool_handle pool, occ_pool_stats_t* out_stats);
OCC_API void         occ_pool_destroy(occ_pool_handle pool);

/* Runtime Capture Graphs */
typedef struct occ_graph_t* occ_graph_handle;

OCC_API occ_status_t occ_graph_begin_capture(occ_device_handle device, occ_graph_handle* out_graph);
OCC_API occ_status_t occ_graph_add_launch(occ_graph_handle graph, occ_kernel_handle kernel,
                                          occ_launch_config_t cfg, void** kernel_args, size_t arg_count);
OCC_API occ_status_t occ_graph_end_capture(occ_graph_handle graph);
OCC_API occ_status_t occ_graph_launch(occ_graph_handle graph, occ_stream_handle stream);
OCC_API void         occ_graph_destroy(occ_graph_handle graph);

/* Composable Compiler Pass Pipeline */
typedef struct occ_pipeline_t* occ_pipeline_handle;

typedef struct occ_ir_buffer_t {
    uint8_t* data;
    size_t size;
    char format_tag[64];
} occ_ir_buffer_t;

typedef occ_status_t (*occ_pass_fn)(const occ_ir_buffer_t* input, occ_ir_buffer_t* output, void* user_data);

OCC_API occ_status_t occ_pipeline_create(occ_pipeline_handle* out_pipeline);
OCC_API occ_status_t occ_pipeline_add_pass(occ_pipeline_handle pipeline, const char* name,
                                           occ_pass_fn fn, void* user_data);
OCC_API occ_status_t occ_pipeline_add_builtin(occ_pipeline_handle pipeline, const char* builtin_name);
OCC_API occ_status_t occ_pipeline_run(occ_pipeline_handle pipeline, const occ_ir_buffer_t* input,
                                      occ_ir_buffer_t* output);
OCC_API void         occ_pipeline_destroy(occ_pipeline_handle pipeline);
OCC_API void         occ_ir_buffer_free(occ_ir_buffer_t* buf);

#ifdef __cplusplus
}
#endif
#endif /* OCC_EXT_H */

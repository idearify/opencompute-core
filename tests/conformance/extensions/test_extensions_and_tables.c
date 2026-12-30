#include "occ/occ.h"
#include "occ/occ_ext.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef const char* (*ping_fn)(void);

static const char* kIncIR =
    "OCC_IR_V1\n"
    "KERNEL add_vec(a, b, out, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "  LOAD r0 a gid\n"
    "  LOAD r1 b gid\n"
    "  ADD r2 r0 r1\n"
    "  STORE out gid r2\n"
    "END\n";

int main(void) {
    uint32_t count = 0;
    uint32_t ver = 0;
    uint32_t i, ref_idx = 0;
    occ_device_handle dev = NULL;
    occ_stream_handle stream = NULL;
    occ_math_linalg_v1_t* linalg = NULL;
    occ_comm_collective_v1_t* comm = NULL;
    occ_event_handle ev0 = NULL, ev1 = NULL;
    occ_pool_handle pool = NULL;
    occ_pool_stats_t stats;
    occ_graph_handle graph = NULL;
    occ_module_handle mod = NULL;
    occ_kernel_handle kern = NULL;
    ping_fn ping;

    assert(occ_init(NULL, &count) == OCC_SUCCESS && count >= 2);
    for (i = 0; i < count; ++i) {
        occ_device_info_t info;
        assert(occ_device_get_info(i, &info) == OCC_SUCCESS);
        if (strcmp(info.provider_id, "occ.ref_cpu") == 0) {
            ref_idx = i;
            break;
        }
    }

    assert(occ_query_extension(ref_idx, "occ.ext.ref_cpu", &ver) == OCC_SUCCESS && ver >= 1);
    assert(occ_query_extension(ref_idx, "occ.ext.fp8_fp4", &ver) == OCC_SUCCESS && ver >= 1);
    assert(occ_query_extension(ref_idx, "occ.ext.does_not_exist", &ver) == OCC_ERROR_UNSUPPORTED);

    ping = (ping_fn)occ_get_proc_address("occ_ref_cpu_ping");
    assert(ping != NULL && strcmp(ping(), "occ.ref_cpu.v1") == 0);

    assert(occ_device_create(ref_idx, &dev) == OCC_SUCCESS);
    assert(occ_stream_create(dev, &stream) == OCC_SUCCESS);

    /* Acquire math.linalg.v1 table and verify GEMM + AXPY + DOT */
    assert(occ_acquire_table(dev, "math.linalg.v1", 1, NULL, (void**)&linalg) == OCC_SUCCESS);
    assert(linalg && linalg->table_version == 1);
    {
        float x[4] = {1, 2, 3, 4}, y[4] = {10, 20, 30, 40};
        float dot = 0.0f;
        float A[4] = {1, 2, 3, 4}, B[4] = {5, 6, 7, 8}, C[4] = {0, 0, 0, 0};
        assert(linalg->axpy_f32(stream, 4, 2.0f, x, y) == OCC_SUCCESS);
        assert(fabsf(y[3] - 48.0f) < 1e-4f);
        assert(linalg->dot_f32(stream, 4, x, x, &dot) == OCC_SUCCESS);
        assert(fabsf(dot - 30.0f) < 1e-4f);
        assert(linalg->gemm_f32(stream, 2, 2, 2, 1.0f, A, B, 0.0f, C) == OCC_SUCCESS);
        assert(fabsf(C[0] - 19.0f) < 1e-4f && fabsf(C[3] - 50.0f) < 1e-4f);
    }

    /* Acquire comm.collective.v1 table */
    assert(occ_acquire_table(dev, "comm.collective.v1", 1, NULL, (void**)&comm) == OCC_SUCCESS);
    {
        float send[4] = {1, 2, 3, 4}, recv[4] = {0};
        assert(comm->allreduce_f32(stream, 4, send, recv, 4) == OCC_SUCCESS);
        assert(fabsf(recv[2] - 12.0f) < 1e-4f);
    }

    /* Events */
    assert(occ_event_create(dev, &ev0) == OCC_SUCCESS);
    assert(occ_event_create(dev, &ev1) == OCC_SUCCESS);
    assert(occ_event_record(ev0, stream) == OCC_SUCCESS);
    assert(occ_event_record(ev1, stream) == OCC_SUCCESS);
    {
        double ms = -1.0;
        assert(occ_event_elapsed_ms(ev0, ev1, &ms) == OCC_SUCCESS && ms >= 0.0);
    }
    occ_event_destroy(ev1);
    occ_event_destroy(ev0);

    /* Memory Pool reuse check */
    assert(occ_pool_create(dev, &pool) == OCC_SUCCESS);
    {
        void *p1 = NULL, *p2 = NULL;
        assert(occ_pool_alloc(pool, 1024, &p1) == OCC_SUCCESS);
        assert(occ_pool_free(pool, p1) == OCC_SUCCESS);
        assert(occ_pool_alloc(pool, 512, &p2) == OCC_SUCCESS);
        assert(p1 == p2); /* reused cached block */
        assert(occ_pool_get_stats(pool, &stats) == OCC_SUCCESS);
        assert(stats.pool_hits == 1 && stats.pool_misses == 1);
    }
    occ_pool_destroy(pool);

    /* Capture Graph record & replay */
    {
        occ_payload_desc_t p = { "occ.ir.v1", kIncIR, strlen(kIncIR), NULL };
        void *d_a = NULL, *d_b = NULL, *d_out = NULL;
        uint32_t n = 16;
        float a[16], b[16], out[16] = {0};
        occ_launch_config_t cfg = { 1, 1, 1, 16, 1, 1, 0, NULL };
        void* args[4];
        for (i = 0; i < 16; ++i) { a[i] = (float)i; b[i] = 100.0f; }

        assert(occ_malloc(dev, sizeof(a), &d_a) == OCC_SUCCESS);
        assert(occ_malloc(dev, sizeof(b), &d_b) == OCC_SUCCESS);
        assert(occ_malloc(dev, sizeof(out), &d_out) == OCC_SUCCESS);
        assert(occ_memcpy_h2d_async(stream, d_a, a, sizeof(a)) == OCC_SUCCESS);
        assert(occ_memcpy_h2d_async(stream, d_b, b, sizeof(b)) == OCC_SUCCESS);
        assert(occ_module_load_payload(dev, &p, &mod) == OCC_SUCCESS);
        assert(occ_kernel_get(mod, "add_vec", &kern) == OCC_SUCCESS);

        args[0] = &d_a; args[1] = &d_b; args[2] = &d_out; args[3] = &n;
        assert(occ_graph_begin_capture(dev, &graph) == OCC_SUCCESS);
        assert(occ_graph_add_launch(graph, kern, cfg, args, 4) == OCC_SUCCESS);
        assert(occ_graph_end_capture(graph) == OCC_SUCCESS);
        assert(occ_graph_launch(graph, stream) == OCC_SUCCESS);
        assert(occ_memcpy_d2h_async(stream, out, d_out, sizeof(out)) == OCC_SUCCESS);
        assert(occ_stream_synchronize(stream) == OCC_SUCCESS);
        assert(fabsf(out[7] - 107.0f) < 1e-4f);

        occ_graph_destroy(graph);
        occ_kernel_destroy(kern);
        occ_module_destroy(mod);
        (void)occ_free(dev, d_out);
        (void)occ_free(dev, d_b);
        (void)occ_free(dev, d_a);
    }

    occ_stream_destroy(stream);
    occ_device_destroy(dev);
    occ_shutdown();

    printf("test_extensions_and_tables PASSED\n");
    return 0;
}

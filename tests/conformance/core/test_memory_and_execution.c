#include "occ/occ.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const char* kVecAddIR =
    "OCC_IR_V1\n"
    "KERNEL vec_add(a, b, out, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "  LOAD r0 a gid\n"
    "  LOAD r1 b gid\n"
    "  ADD r2 r0 r1\n"
    "  STORE out gid r2\n"
    "END\n";

static const char* kSaxpyIR =
    "OCC_IR_V1\n"
    "KERNEL saxpy(x, y, alpha, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "  LOAD r0 x gid\n"
    "  LOAD r1 y gid\n"
    "  SCALE r2 r0 alpha\n"
    "  ADD r3 r2 r1\n"
    "  STORE y gid r3\n"
    "END\n";

int main(void) {
    uint32_t count = 0;
    occ_device_handle dev = NULL;
    occ_stream_handle stream = NULL;
    occ_module_handle mod_add = NULL, mod_saxpy = NULL;
    occ_kernel_handle k_add = NULL, k_saxpy = NULL;
    void *d_a = NULL, *d_b = NULL, *d_out = NULL;
    const uint32_t N = 128;
    float h_a[128], h_b[128], h_out[128];
    float alpha = 2.5f;
    uint32_t n_arg = N;
    uint32_t i;

    for (i = 0; i < N; ++i) {
        h_a[i] = (float)i * 0.5f;
        h_b[i] = (float)(N - i);
        h_out[i] = 0.0f;
    }

    assert(occ_init(NULL, &count) == OCC_SUCCESS && count >= 1);
    assert(occ_device_create(0, &dev) == OCC_SUCCESS);
    assert(occ_stream_create(dev, &stream) == OCC_SUCCESS);

    assert(occ_malloc(dev, N * sizeof(float), &d_a) == OCC_SUCCESS);
    assert(occ_malloc(dev, N * sizeof(float), &d_b) == OCC_SUCCESS);
    assert(occ_malloc(dev, N * sizeof(float), &d_out) == OCC_SUCCESS);

    assert(occ_memcpy_h2d_async(stream, d_a, h_a, N * sizeof(float)) == OCC_SUCCESS);
    assert(occ_memcpy_h2d_async(stream, d_b, h_b, N * sizeof(float)) == OCC_SUCCESS);

    {
        occ_payload_desc_t p1 = { "occ.ir.v1", kVecAddIR, strlen(kVecAddIR), NULL };
        occ_payload_desc_t p2 = { "occ.ir.v1", kSaxpyIR, strlen(kSaxpyIR), NULL };
        assert(occ_module_load_payload(dev, &p1, &mod_add) == OCC_SUCCESS);
        assert(occ_module_load_payload(dev, &p2, &mod_saxpy) == OCC_SUCCESS);
    }

    assert(occ_kernel_get(mod_add, "vec_add", &k_add) == OCC_SUCCESS);
    assert(occ_kernel_get(mod_saxpy, "saxpy", &k_saxpy) == OCC_SUCCESS);

    /* Chained memory-ordering litmus test: vec_add -> saxpy -> D2H -> sync */
    {
        occ_launch_config_t cfg = { 4, 1, 1, 32, 1, 1, 0, NULL };
        void* add_args[] = { &d_a, &d_b, &d_out, &n_arg };
        void* saxpy_args[] = { &d_a, &d_out, &alpha, &n_arg };
        assert(occ_launch_kernel(stream, k_add, cfg, add_args, 4) == OCC_SUCCESS);
        assert(occ_launch_kernel(stream, k_saxpy, cfg, saxpy_args, 4) == OCC_SUCCESS);
    }

    assert(occ_memcpy_d2h_async(stream, h_out, d_out, N * sizeof(float)) == OCC_SUCCESS);
    assert(occ_stream_synchronize(stream) == OCC_SUCCESS);

    for (i = 0; i < N; ++i) {
        float expected = (h_a[i] + h_b[i]) + alpha * h_a[i];
        assert(fabsf(h_out[i] - expected) < 1e-4f);
    }

    occ_kernel_destroy(k_saxpy);
    occ_kernel_destroy(k_add);
    occ_module_destroy(mod_saxpy);
    occ_module_destroy(mod_add);
    assert(occ_free(dev, d_out) == OCC_SUCCESS);
    assert(occ_free(dev, d_b) == OCC_SUCCESS);
    assert(occ_free(dev, d_a) == OCC_SUCCESS);
    occ_stream_destroy(stream);
    occ_device_destroy(dev);
    occ_shutdown();

    printf("test_memory_and_execution PASSED\n");
    return 0;
}

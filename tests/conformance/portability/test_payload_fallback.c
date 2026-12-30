#include "occ/occ.h"
#include "occ/occ_ext.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const char* kFmaCandidateIR =
    "OCC_IR_V1\n"
    "KERNEL fma_demo(a, b, c, out, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "  LOAD r0 a gid\n"
    "  LOAD r1 b gid\n"
    "  LOAD r2 c gid\n"
    "  MUL r3 r0 r1\n"
    "  ADD r4 r3 r2\n"
    "  STORE out gid r4\n"
    "END\n";

int main(void) {
    uint32_t count = 0, i;
    uint32_t ref_idx = 0, pir_idx = 0;
    int found_ref = 0, found_pir = 0;
    occ_pipeline_handle pipe = NULL;
    occ_ir_buffer_t in_buf, pir_buf, fused_buf, mlir_buf;
    const uint8_t fake_vendor_bin[] = { 0xDE, 0xAD, 0xBE, 0xEF };

    /* 1. Run compiler pass pipeline: validate -> fuse_fma -> emit_mlir & lower_pir */
    memset(&in_buf, 0, sizeof(in_buf));
    memset(&pir_buf, 0, sizeof(pir_buf));
    memset(&fused_buf, 0, sizeof(fused_buf));
    memset(&mlir_buf, 0, sizeof(mlir_buf));
    in_buf.data = (uint8_t*)kFmaCandidateIR;
    in_buf.size = strlen(kFmaCandidateIR);
    strcpy(in_buf.format_tag, "occ.ir.v1");

    assert(occ_pipeline_create(&pipe) == OCC_SUCCESS);
    assert(occ_pipeline_add_builtin(pipe, "ir.validate") == OCC_SUCCESS);
    assert(occ_pipeline_add_builtin(pipe, "ir.fuse_fma") == OCC_SUCCESS);
    assert(occ_pipeline_run(pipe, &in_buf, &fused_buf) == OCC_SUCCESS);
    assert(strstr((const char*)fused_buf.data, "FMA ") != NULL);
    occ_pipeline_destroy(pipe);

    assert(occ_pipeline_create(&pipe) == OCC_SUCCESS);
    assert(occ_pipeline_add_builtin(pipe, "ir.emit_mlir") == OCC_SUCCESS);
    assert(occ_pipeline_run(pipe, &fused_buf, &mlir_buf) == OCC_SUCCESS);
    assert(strstr((const char*)mlir_buf.data, "math.fma") != NULL);
    occ_pipeline_destroy(pipe);

    assert(occ_pipeline_create(&pipe) == OCC_SUCCESS);
    assert(occ_pipeline_add_builtin(pipe, "ir.lower_pir") == OCC_SUCCESS);
    assert(occ_pipeline_run(pipe, &fused_buf, &pir_buf) == OCC_SUCCESS);
    assert(strcmp(pir_buf.format_tag, "occ.pir.v1") == 0);
    occ_pipeline_destroy(pipe);

    /* 2. Init runtime & locate both providers */
    assert(occ_init(NULL, &count) == OCC_SUCCESS && count >= 2);
    for (i = 0; i < count; ++i) {
        occ_device_info_t info;
        assert(occ_device_get_info(i, &info) == OCC_SUCCESS);
        if (strcmp(info.provider_id, "occ.ref_cpu") == 0) { ref_idx = i; found_ref = 1; }
        if (strcmp(info.provider_id, "occ.portable_ir") == 0) { pir_idx = i; found_pir = 1; }
    }
    assert(found_ref && found_pir);

    {
        occ_payload_desc_t bundle[3] = {
            { "x.unknown.vendor_bin", fake_vendor_bin, sizeof(fake_vendor_bin), NULL },
            { "occ.pir.v1",           pir_buf.data,    pir_buf.size,            NULL },
            { "occ.ir.v1",            kFmaCandidateIR, strlen(kFmaCandidateIR), NULL },
        };

        /* ref_cpu skips index 0 and 1, selects index 2 (occ.ir.v1) */
        {
            occ_device_handle dev = NULL;
            occ_module_handle mod = NULL;
            size_t chosen = 99;
            assert(occ_device_create(ref_idx, &dev) == OCC_SUCCESS);
            assert(occ_module_load_bundle(dev, bundle, 3, &mod, &chosen) == OCC_SUCCESS);
            assert(chosen == 2);
            occ_module_destroy(mod);
            occ_device_destroy(dev);
        }

        /* portable_ir skips index 0, selects index 1 (occ.pir.v1) and executes fused FMA */
        {
            occ_device_handle dev = NULL;
            occ_stream_handle stream = NULL;
            occ_module_handle mod = NULL;
            occ_kernel_handle kern = NULL;
            size_t chosen = 99;
            void *d_a = NULL, *d_b = NULL, *d_c = NULL, *d_out = NULL;
            uint32_t n = 32;
            float a[32], b[32], c[32], out[32] = {0};
            occ_launch_config_t cfg = { 1, 1, 1, 32, 1, 1, 0, NULL };
            void* args[5];

            for (i = 0; i < n; ++i) {
                a[i] = (float)i;
                b[i] = 3.0f;
                c[i] = 5.0f;
            }

            assert(occ_device_create(pir_idx, &dev) == OCC_SUCCESS);
            assert(occ_stream_create(dev, &stream) == OCC_SUCCESS);
            assert(occ_module_load_bundle(dev, bundle, 3, &mod, &chosen) == OCC_SUCCESS);
            assert(chosen == 1);
            assert(occ_kernel_get(mod, "fma_demo", &kern) == OCC_SUCCESS);

            assert(occ_malloc(dev, sizeof(a), &d_a) == OCC_SUCCESS);
            assert(occ_malloc(dev, sizeof(b), &d_b) == OCC_SUCCESS);
            assert(occ_malloc(dev, sizeof(c), &d_c) == OCC_SUCCESS);
            assert(occ_malloc(dev, sizeof(out), &d_out) == OCC_SUCCESS);

            assert(occ_memcpy_h2d_async(stream, d_a, a, sizeof(a)) == OCC_SUCCESS);
            assert(occ_memcpy_h2d_async(stream, d_b, b, sizeof(b)) == OCC_SUCCESS);
            assert(occ_memcpy_h2d_async(stream, d_c, c, sizeof(c)) == OCC_SUCCESS);

            args[0] = &d_a; args[1] = &d_b; args[2] = &d_c; args[3] = &d_out; args[4] = &n;
            assert(occ_launch_kernel(stream, kern, cfg, args, 5) == OCC_SUCCESS);
            assert(occ_memcpy_d2h_async(stream, out, d_out, sizeof(out)) == OCC_SUCCESS);
            assert(occ_stream_synchronize(stream) == OCC_SUCCESS);

            for (i = 0; i < n; ++i) {
                float expected = a[i] * b[i] + c[i];
                assert(fabsf(out[i] - expected) < 1e-4f);
            }

            (void)occ_free(dev, d_out);
            (void)occ_free(dev, d_c);
            (void)occ_free(dev, d_b);
            (void)occ_free(dev, d_a);
            occ_kernel_destroy(kern);
            occ_module_destroy(mod);
            occ_stream_destroy(stream);
            occ_device_destroy(dev);
        }

        /* Bundle containing only unknown payloads MUST return OCC_ERROR_INCOMPATIBLE_PAYLOAD */
        {
            occ_device_handle dev = NULL;
            occ_module_handle mod = NULL;
            assert(occ_device_create(ref_idx, &dev) == OCC_SUCCESS);
            assert(occ_module_load_bundle(dev, bundle, 1, &mod, NULL) == OCC_ERROR_INCOMPATIBLE_PAYLOAD);
            occ_device_destroy(dev);
        }
    }

    occ_ir_buffer_free(&mlir_buf);
    occ_ir_buffer_free(&pir_buf);
    occ_ir_buffer_free(&fused_buf);
    occ_shutdown();

    printf("test_payload_fallback PASSED\n");
    return 0;
}

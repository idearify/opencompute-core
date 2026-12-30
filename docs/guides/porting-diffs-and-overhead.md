# Side-by-Side Porting Diffs, Overhead & Failure Modes

Standards earn trust by showing **exact diffs, real overhead measurements, and honest failure modes**—not abstract pitch decks.

## 1. Side-by-Side Diff: CUDA Runtime API vs. OpenCompute Core (OCC)

```diff
- #include <cuda_runtime.h>
+ #include "occ/occ.h"

- int count = 0; cudaGetDeviceCount(&count);
+ uint32_t count = 0; occ_init(NULL, &count);
+ occ_device_handle dev = NULL; occ_device_create(0, &dev);

- cudaStream_t s; cudaStreamCreate(&s);
+ occ_stream_handle s = NULL; occ_stream_create(dev, &s);

- float *da, *db, *dc;
- cudaMalloc(&da, n * sizeof(float));
+ void *da = NULL, *db = NULL, *dc = NULL;
+ occ_malloc(dev, n * sizeof(float), &da);

- cudaMemcpyAsync(da, ha, bytes, cudaMemcpyHostToDevice, s);
+ occ_memcpy_h2d_async(s, da, ha, bytes);

- vec_add<<<grid, block, 0, s>>>(da, db, dc, n);
+ occ_payload_desc_t bundle[] = {
+     { "x.gpu.native", native_bin, native_sz, NULL },
+     { "occ.pir.v1",   pir_bin,    pir_sz,    NULL },
+     { "occ.ir.v1",    ir_txt,     ir_sz,     NULL },
+ };
+ occ_module_handle mod; size_t selected = 0;
+ occ_module_load_bundle(dev, bundle, 3, &mod, &selected);
+ occ_kernel_handle k; occ_kernel_get(mod, "vec_add", &k);
+ occ_launch_config_t cfg = { grid, 1, 1, block, 1, 1, 0, NULL };
+ void* args[] = { &da, &db, &dc, &n };
+ occ_launch_kernel(s, k, cfg, args, 4);

- cudaStreamSynchronize(s);
+ occ_stream_synchronize(s);
```

### Library Call Diff (`cuBLAS` vs. `acquire_table`)

```diff
- cublasHandle_t h; cublasCreate(&h);
- cublasSgemm(h, ..., alpha, A, lda, B, ldb, beta, C, ldc);
+ occ_math_linalg_v1_t* linalg = NULL;
+ occ_acquire_table(dev, "math.linalg.v1", 1, NULL, (void**)&linalg);
+ linalg->gemm_f32(s, m, n, k, alpha, A, B, beta, C);
```

## 2. Where Overhead Lives

| Layer | Cost Profile | Mitigation |
| --- | --- | --- |
| `occ_init()` manifest scan | One-time process startup (~1–5 ms scanning JSON files + `LoadLibrary`/`dlopen`) | Call once per process; cache handles |
| Handle wrapper indirection | One pointer dereference (`dev->vtable->fn`) per API call | Negligible compared to device launch latency |
| `p_next` chain validation | O(chain length), capped at `OCC_EXT_CHAIN_MAX_DEPTH` (64) | Keep chains short (typically 0–3 structs) |
| Python `ctypes` + DLPack copy | Marshaling `void*` args + `.copy()` only if caller releases `Buffer` | Pass `np.from_dlpack(d_out)` directly while `Buffer` lives for true zero-copy |

## 3. Honest Failure Modes (When Fallback Hurts)

Fallback guarantees **correctness**, never free peak performance. Watch for these traps:

1. **Silent Fallback to `occ.ir.v1` / `occ.ref_cpu`:** If a bundle omits the target GPU's native `format_tag` (or its `provider_id` fails manifest parsing), OCC falls back cleanly to portable IR—orders of magnitude slower than native silicon.
   - **Fix:** Always inspect `out_selected_index` from `occ_module_load_bundle()` and assert `selected == 0` in performance-critical CI jobs.
2. **Missing `required` Extension vs. Advisory Degradation:** Setting `required = 0` on `OCC_EXT_TYPE_FP8_SCALING` allows software fallback, which can mask throughput regressions.
   - **Fix:** Use `required = 1` in production latency-sensitive deployments where fallback is unacceptable.
3. **Unpooled Small Allocations:** Repeated `occ_malloc`/`occ_free` calls inside decode loops add driver overhead.
   - **Fix:** Use `occ_pool_create` / `occ_pool_alloc` and `occ_graph_begin_capture` for steady-state loops.

Run the live parity & latency comparison anytime:
```bash
python examples/benchmarks/multi_backend_bench.py
```

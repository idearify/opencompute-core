# Guide — Porting Kernels to OpenCompute Core

This guide walks through porting an existing SIMT/data-parallel kernel (CUDA, HIP, SYCL, or OpenCL) to OCC with portable multi-payload fallback.

## 1. Concept Mapping

| CUDA / HIP | OpenCompute Core (OCC) |
| --- | --- |
| `cudaInit` / device count | `occ_init(p_next, &device_count)` |
| `cudaSetDevice` / context | `occ_device_create(idx, &dev)` |
| `cudaStreamCreate` | `occ_stream_create(dev, &stream)` |
| `cudaMalloc` / `cudaFree` | `occ_malloc(dev, bytes, &ptr)` / `occ_free(dev, ptr)` |
| `cudaMemcpyAsync` | `occ_memcpy_h2d_async` / `occ_memcpy_d2h_async` |
| `cudaEventCreate` / `Record` | `occ_event_create` / `occ_event_record` / `occ_event_elapsed_ms` |
| `cudaGraphBeginCapture` | `occ_graph_begin_capture` / `occ_graph_end_capture` / `occ_graph_launch` |
| `blockIdx.x * blockDim.x + threadIdx.x` | `LET gid = GLOBAL_ID_X` |
| `cuModuleLoadData` + fatbin | `occ_module_load_bundle(dev, payloads, n, &mod, &chosen)` |
| `cuBLAS` / `nccl` | `occ_acquire_table(dev, "math.linalg.v1", ...)` |

## 2. Example: Porting `saxpy` (`y = a * x + y`)

### Step A: Express in `occ.ir.v1`
```text
OCC_IR_V1
KERNEL saxpy(x, y, alpha, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 x gid
  LOAD r1 y gid
  SCALE r2 r0 alpha
  ADD r3 r2 r1
  STORE y gid r3
END
```

### Step B: Optimize & Lower with the Compiler Pipeline
```c
occ_pipeline_handle pipe = NULL;
occ_pipeline_create(&pipe);
occ_pipeline_add_builtin(pipe, "ir.validate");
occ_pipeline_add_builtin(pipe, "ir.fuse_fma");
occ_pipeline_add_builtin(pipe, "ir.lower_pir");

occ_ir_buffer_t in = { saxpy_ir, strlen(saxpy_ir), "occ.ir.v1" };
occ_ir_buffer_t pir = {0};
occ_pipeline_run(pipe, &in, &pir);
```

### Step C: Bundle Native + Portable Payloads
Always bundle any vendor-specific payload first, followed by `"occ.pir.v1"` and `"occ.ir.v1"`:

```c
occ_payload_desc_t bundle[] = {
    { "x.my_npu.bin",  native_bin, native_size, NULL }, /* fastest if present */
    { "occ.pir.v1",    pir.data,   pir.size,    NULL }, /* portable_ir backend */
    { "occ.ir.v1",     saxpy_ir,   strlen(saxpy_ir), NULL }, /* ref_cpu fallback */
};
size_t selected = 0;
occ_module_load_bundle(dev, bundle, 3, &mod, &selected);
```

## 3. Safe Use of `p_next` Extensions

- Use `required = 0` for performance hints (e.g., `OCC_EXT_TYPE_STREAM_PRIORITY`, cache hints) so providers lacking the extension ignore it gracefully.
- Use `required = 1` only when correctness depends on the extension (e.g., strict FP8 microscaling semantics in RFC-0001).

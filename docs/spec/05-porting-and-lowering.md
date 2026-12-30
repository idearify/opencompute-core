# Spec 05 — Porting, Lowering & Compiler Pass Pipeline

## 1. Progressive Lowering Architecture

OCC separates front-end graph/kernel authoring from hardware-specific code generation through composable pass pipelines (`occ_pipeline_*`):

```text
  PyTorch / JAX / CUDA-like / MLIR
                 │
                 ▼
       [ StableHLO / occ.ir.v1 ]
                 │
         ┌───────┴────────┐
         ▼                ▼
    ir.validate      Custom Pass Plug-Ins
         │            (fusion, tiling, quantization)
         ▼
    ir.fuse_fma  (MUL + ADD -> FMA)
         │
    ┌────┴──────────────────┐
    ▼                       ▼
 ir.lower_pir          ir.emit_mlir
 (occ.pir.v1)     (MLIR / StableHLO text)
    │                       │
    ▼                       ▼
 portable_ir          External LLVM / IREE /
   backend              SPIR-V / ISA Emitters
```

## 2. Built-In Compiler Passes

| Pass Name | Input | Output | Purpose |
| --- | --- | --- | --- |
| `"ir.validate"` | `occ.ir.v1` | `occ.ir.v1` | Checks header magic, kernel declarations, register bounds, and operand syntax |
| `"ir.fuse_fma"` | `occ.ir.v1` | `occ.ir.v1` | Pattern-matches `MUL r_tmp a b` followed by `ADD r_dst r_tmp c` (or `c r_tmp`) into single `FMA r_dst a b c` |
| `"ir.lower_pir"` | `occ.ir.v1` | `occ.pir.v1` | Compiles text IR into compact `"OPIR"` binary bytecode |
| `"ir.emit_mlir"` | `occ.ir.v1` | MLIR text | Emits clean `module { func.func @... }` dialect for LLVM/MLIR/IREE downstream toolchains |

Custom passes register directly with `occ_pipeline_add_pass(pipeline, "my.pass", fn, user_data)` so hardware providers can inject tiling, vectorization, or ISA lowering without modifying core compiler code.

## 3. Standard Library Function Tables

Providers accelerate common kernels by implementing well-known tables via `acquire_table`:

- **`"math.linalg.v1"` (`occ_math_linalg_v1_t`)**:
  - `axpy_f32(stream, n, alpha, x, y)` — `y = alpha * x + y`
  - `gemm_f32(stream, m, n, k, alpha, a, b, beta, c)` — `C = alpha * A*B + beta * C`
  - `dot_f32(stream, n, x, y, out_scalar)` — dot product reduction
- **`"comm.collective.v1"` (`occ_comm_collective_v1_t`)**:
  - `allreduce_f32(stream, count, send_buf, recv_buf, rank_count)` — multi-rank sum reduction

## 4. Fallback Rules

When a specialized library table or native payload tag is unavailable on the target device, applications SHOULD:
1. Check `occ_acquire_table() == OCC_SUCCESS` and fall back to portable `occ.ir.v1`/`occ.pir.v1` kernels when `OCC_ERROR_UNSUPPORTED` is returned.
2. Always include `"occ.ir.v1"` or `"occ.pir.v1"` as the trailing entry in every `occ_module_load_bundle()` array.
3. Mark opportunistic optimization hints in `p_next` with `required = 0` so fallback providers continue cleanly.

# Spec 04 — Canonical IR & Tagged Payload Envelopes

## 1. Tagged Payload Envelope (`occ_payload_desc_t`)

Kernels and compiled graphs enter OCC through a self-describing envelope:

```c
typedef struct occ_payload_desc_t {
    const char* format_tag;
    const void* bytes;
    size_t size;
    const occ_ext_header_t* p_next;
} occ_payload_desc_t;
```

Standard format tags:

| Tag | Encoding | Description |
| --- | --- | --- |
| `"occ.ir.v1"` | UTF-8 text | Canonical portable kernel IR parsed by `ref_cpu` and compiler passes |
| `"occ.pir.v1"` | Binary (`"OPIR"` magic) | Compact portable bytecode executed by `portable_ir` |
| `"occ.spirv.v1"` | Binary (`0x07230203` magic) | SPIR-V compute module envelope for Vulkan/OpenCL-class drivers |
| `"occ.stablehlo.v1"` | Text/MLIR bytecode | MLIR StableHLO graph module (for IREE/MLIR plug-ins) |
| `"x.<vendor>.<fmt>"` | Opaque binary | Provider-specific ISA/fatbin payload |

## 2. Canonical `occ.ir.v1` Grammar

`occ.ir.v1` is a deterministic, human-readable SSA-like register IR for portable conformance and lowering:

```text
OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
```

Supported instructions:
- `LET <reg> = GLOBAL_ID_X | GLOBAL_ID_Y | BLOCK_ID_X | THREAD_ID_X | BLOCK_DIM_X`
- `CONST_F32 <reg> <float_literal>`
- `CONST_U32 <reg> <uint_literal>`
- `IF_GE <reg_a> <reg_or_param_b> RET`
- `LOAD <dst_reg> <buf_param> <idx_reg>`
- `STORE <buf_param> <idx_reg> <src_reg>`
- `ADD | SUB | MUL | DIV <dst> <a> <b>`
- `FMA <dst> <a> <b> <c>` (`dst = a * b + c`)
- `RELU <dst> <a>` (`dst = max(a, 0.0f)`)
- `SCALE <dst> <a> <scalar_param>` (`dst = a * *(float*)param`)

Arguments passed in `occ_launch_kernel(..., kernel_args, arg_count)` match `<param_list>` positionally:
- Buffer parameters: pointer to device memory pointer (`void**`, i.e., `kernel_args[i] = &d_ptr`).
- Scalar parameters (`n`, `alpha`): pointer to `uint32_t` or `float` (`kernel_args[i] = &n`).

## 3. Binary `occ.pir.v1` Wire Format

Compact little-endian bytecode emitted by the `"ir.lower_pir"` compiler pass:
- Bytes `0..3`: Magic `"OPIR"` (`0x4F, 0x50, 0x49, 0x52`)
- Bytes `4..7`: Version `uint32_t` (`1`)
- Bytes `8..11`: Kernel count `uint32_t`
- Per kernel: `name_len`, `name`, `param_count`, `param_names[]`, `instr_count`, packed fixed-size `occ_ir_instr_t` array.

## 4. Multi-Payload Bundles & Deterministic Fallback

Applications ship a prioritized array of `occ_payload_desc_t` via `occ_module_load_bundle()`:

```c
occ_payload_desc_t bundle[] = {
    { "x.custom.isa_v9", isa_bytes, isa_size, NULL },
    { "occ.pir.v1",      pir_bytes, pir_size, NULL },
    { "occ.ir.v1",       ir_text,   ir_size,  NULL },
};
size_t chosen = 0;
occ_module_load_bundle(dev, bundle, 3, &mod, &chosen);
```

Selection algorithm:
1. Iterate `i = 0 .. payload_count - 1`.
2. Call `module_load_payload(dev, &payloads[i], &mod)`.
3. On `OCC_SUCCESS`, record `*out_selected_index = i` and return `OCC_SUCCESS`.
4. On `OCC_ERROR_INCOMPATIBLE_PAYLOAD`, continue to `i + 1`.
5. On any other error (e.g., `OCC_ERROR_UNSUPPORTED` from a `required` `p_next` extension), abort immediately and return that error.
6. If all payloads are incompatible, return `OCC_ERROR_INCOMPATIBLE_PAYLOAD`.

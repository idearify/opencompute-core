# Spec 01 — Memory & Execution Model

## 1. Execution Hierarchy

OpenCompute Core (OCC) models parallel execution as a portable three-level hierarchy mapped cleanly onto GPUs, multicore CPUs, NPUs, DSPs, and FPGAs:

1. **Grid (`grid_x, grid_y, grid_z`):** Total number of work-groups (thread blocks / tiles) dispatched by a single `occ_launch_kernel` invocation.
2. **Block / Tile (`block_x, block_y, block_z`):** Cooperating work-items sharing on-chip scratchpad memory (`shared_mem_bytes`) and synchronizing at block barriers.
3. **Subgroup / Warp:** Implementation-defined lockstep or vector lane group within a block. Portable kernels MUST NOT assume a fixed warp width (e.g., 32 vs. 64 vs. 16) unless gated by an explicit extension query.

Built-in coordinate bindings in `occ.ir.v1`:
- `GLOBAL_ID_X = block_id_x * block_dim_x + thread_id_x`
- `GLOBAL_ID_Y = block_id_y * block_dim_y + thread_id_y`
- `BLOCK_ID_X`, `THREAD_ID_X`, `BLOCK_DIM_X`

## 2. Address Spaces

| Space | Scope | Allocation API |
| --- | --- | --- |
| **Global Device Memory** | Visible to all blocks in a kernel and persistent across launches | `occ_malloc` / `occ_free` (or `occ_pool_alloc`) |
| **Shared / Local Memory** | Private to one block/tile; lifetime equals block execution | `occ_launch_config_t.shared_mem_bytes` |
| **Private / Register File** | Private to one work-item | Compiler-managed registers (`r0..r31`) |
| **Host Memory** | Accessible by CPU; transferred explicitly to/from global memory | Standard OS allocator + `occ_memcpy_{h2d,d2h}_async` |

## 3. Queues (Streams) & Ordering Guarantees

Every `occ_stream_handle` represents a logical FIFO command queue bound to one `occ_device_handle`:

1. **In-Stream Ordering:** Operations enqueued on the same stream (H2D copy, kernel launch, D2H copy, event record) MUST appear to execute strictly in submission order.
2. **Cross-Stream Concurrency:** Operations on distinct streams MAY overlap unless ordered explicitly via events (`occ_event_*`) or host synchronization (`occ_stream_synchronize`).
3. **Host Visibility Litmus Rule:** After `occ_stream_synchronize(stream)` returns `OCC_SUCCESS`, all writes produced by prior commands on `stream` (including D2H transfers) MUST be globally visible to host threads without additional barriers.

## 4. Memory Fences & Atomics

OCC adopts a scoped acquire/release/sequentially-consistent model aligned with C17/Vulkan memory semantics:
- **Work-Item Scope:** Compiler order only.
- **Subgroup Scope:** Synchronization across vector/SIMT lanes.
- **Block Scope:** Orders shared and global memory accesses among work-items in the same block.
- **Device Scope:** Orders global memory accesses across all blocks on the same `occ_device_handle`.
- **System Scope (Optional `EXT`):** Orders accesses across host and peer devices.

## 5. Traps & Fault Propagation

Out-of-bounds global accesses, invalid payload opcodes, or hardware faults MUST NOT silently corrupt unrelated host memory. Conforming providers surface recoverable errors via `occ_status_t` (e.g., `OCC_ERROR_INVALID_ARG`, `OCC_ERROR_INCOMPATIBLE_PAYLOAD`) and fatal hardware resets via `OCC_ERROR_DEVICE_LOST`.

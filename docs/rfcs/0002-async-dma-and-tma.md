# RFC-0002: Asynchronous Tensor/Tile DMA (`occ.ext.async_dma`)

- **Status:** Experimental (`EXP`)
- **Extension Name:** `occ.ext.async_dma`
- **Struct Type:** `OCC_EXT_TYPE_ASYNC_DMA` (`0x00010004u`)
- **Author:** Extensions WG

## 1. Motivation

High-throughput accelerators overlap compute pipelines with asynchronous global-to-shared tile copies (hardware DMA engines, copy queues, TMA-like descriptors). A vendor-neutral descriptor lets compilers express async tile staging without binding to a specific silicon ISA.

## 2. Proposal

Chain `occ_ext_async_dma_t` onto `occ_launch_config_t` or `occ_module_load_payload`:

```c
typedef struct occ_ext_async_dma_t {
    occ_ext_header_t header; /* struct_type = OCC_EXT_TYPE_ASYNC_DMA */
    uint32_t tile_rank;      /* 1D, 2D, or 3D tile copy */
    uint32_t prefetch_depth; /* Pipeline stages (1 = synchronous, >=2 = double/multi-buffered) */
    uint32_t use_barrier;    /* Non-zero to bind block-scope completion barrier */
} occ_ext_async_dma_t;
```

## 3. Semantics

- Providers implementing `occ.ext.async_dma` MUST preserve in-block visibility after the associated barrier releases.
- Providers without hardware DMA MAY accept `required == 0` descriptors and lower copies to standard synchronous loads/stores.

# RFC-0003: Collective Fabrics & `comm.collective.v1`

- **Status:** Experimental (`EXP`)
- **Extension Name:** `occ.ext.collectives`
- **Library Table:** `comm.collective.v1`
- **Struct Type:** `OCC_EXT_TYPE_COLLECTIVE_CONFIG` (`0x00010005u`)
- **Author:** Extensions WG

## 1. Motivation

Distributed training, multi-device simulation, and sharded inference rely on high-bandwidth collective operations (`AllReduce`, `AllGather`, `ReduceScatter`, `Broadcast`). Exposing collectives through a versioned `acquire_table` interface avoids locking applications to a single interconnect library.

## 2. Library Table Contract

```c
typedef struct occ_comm_collective_v1_t {
    uint32_t table_version; /* 1 */
    occ_status_t (*allreduce_f32)(occ_stream_handle stream, size_t count,
                                  const float* send_buf, float* recv_buf,
                                  uint32_t rank_count);
} occ_comm_collective_v1_t;
```

## 3. Optional Config Extension

```c
typedef struct occ_ext_collective_config_t {
    occ_ext_header_t header; /* struct_type = OCC_EXT_TYPE_COLLECTIVE_CONFIG */
    uint32_t world_size;
    uint32_t rank;
    uint32_t algorithm_hint; /* 0 = auto, 1 = ring, 2 = tree */
} occ_ext_collective_config_t;
```

## 4. Conformance Requirements

Providers exposing `"comm.collective.v1"` MUST pass single-node loopback reduction accuracy tests and gracefully return `OCC_ERROR_INVALID_ARG` on null buffers or zero `rank_count`.

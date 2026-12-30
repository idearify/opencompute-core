#ifndef OCC_IR_VM_H
#define OCC_IR_VM_H

#include "occ/occ.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_IR_MAX_KERNELS 16
#define OCC_IR_MAX_PARAMS  16
#define OCC_IR_MAX_INSTRS  128
#define OCC_IR_MAX_REGS    32

#define OCC_PIR_MAGIC      0x5249504Fu /* "OPIR" little-endian */
#define OCC_PIR_VERSION    1u
#define OCC_SPIRV_MAGIC    0x07230203u

typedef enum occ_ir_opcode_t {
    OCC_OP_NOP = 0,
    OCC_OP_LET_BUILTIN,
    OCC_OP_CONST_F32,
    OCC_OP_CONST_U32,
    OCC_OP_IF_GE_RET,
    OCC_OP_LOAD,
    OCC_OP_STORE,
    OCC_OP_ADD,
    OCC_OP_SUB,
    OCC_OP_MUL,
    OCC_OP_DIV,
    OCC_OP_FMA,
    OCC_OP_RELU,
    OCC_OP_SCALE
} occ_ir_opcode_t;

typedef enum occ_ir_builtin_t {
    OCC_BUILTIN_GLOBAL_ID_X = 0,
    OCC_BUILTIN_GLOBAL_ID_Y = 1,
    OCC_BUILTIN_BLOCK_ID_X  = 2,
    OCC_BUILTIN_THREAD_ID_X = 3,
    OCC_BUILTIN_BLOCK_DIM_X = 4
} occ_ir_builtin_t;

typedef struct occ_ir_instr_t {
    uint32_t op;
    uint32_t dst;
    uint32_t src0;
    uint32_t src1;
    uint32_t src2;
    uint32_t flags; /* bit 0: src1 is param index */
    float    imm_f32;
    uint32_t imm_u32;
} occ_ir_instr_t;

typedef struct occ_ir_kernel_t {
    char name[64];
    char param_names[OCC_IR_MAX_PARAMS][32];
    uint32_t param_count;
    occ_ir_instr_t instrs[OCC_IR_MAX_INSTRS];
    uint32_t instr_count;
} occ_ir_kernel_t;

typedef struct occ_ir_module_t {
    occ_ir_kernel_t kernels[OCC_IR_MAX_KERNELS];
    uint32_t kernel_count;
} occ_ir_module_t;

/* Parse textual "occ.ir.v1" into an occ_ir_module_t */
occ_status_t occ_ir_parse_text(const char* text, size_t size, occ_ir_module_t* out_mod);

/* Serialize an occ_ir_module_t back to canonical "occ.ir.v1" text */
occ_status_t occ_ir_format_text(const occ_ir_module_t* mod, char** out_text, size_t* out_size);

/* Encode / decode compact binary "occ.pir.v1" ("OPIR" magic) */
occ_status_t occ_pir_encode(const occ_ir_module_t* mod, uint8_t** out_bytes, size_t* out_size);
occ_status_t occ_pir_decode(const uint8_t* bytes, size_t size, occ_ir_module_t* out_mod);

/* Fuse adjacent MUL + ADD patterns into FMA instructions */
uint32_t occ_ir_pass_fuse_fma_mod(occ_ir_module_t* mod);

/* Emit clean MLIR/StableHLO textual representation */
occ_status_t occ_ir_emit_mlir_text(const occ_ir_module_t* mod, char** out_text, size_t* out_size);

/* Find kernel by name in parsed module */
const occ_ir_kernel_t* occ_ir_find_kernel(const occ_ir_module_t* mod, const char* name);

/* Execute a single kernel across cfg.grid * cfg.block work-items on CPU */
occ_status_t occ_ir_execute_kernel(const occ_ir_kernel_t* kernel,
                                   occ_launch_config_t cfg,
                                   void** kernel_args,
                                   size_t arg_count);

#ifdef __cplusplus
}
#endif
#endif /* OCC_IR_VM_H */

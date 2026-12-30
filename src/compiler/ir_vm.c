#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "ir_vm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sym_table_t {
    char reg_names[OCC_IR_MAX_REGS][32];
    uint32_t reg_count;
} sym_table_t;

static int find_param(const occ_ir_kernel_t* k, const char* name) {
    uint32_t i;
    for (i = 0; i < k->param_count; ++i) {
        if (strcmp(k->param_names[i], name) == 0) return (int)i;
    }
    return -1;
}

static int get_or_add_reg(sym_table_t* st, const char* name, uint32_t* out_idx) {
    uint32_t i;
    for (i = 0; i < st->reg_count; ++i) {
        if (strcmp(st->reg_names[i], name) == 0) {
            *out_idx = i;
            return 0;
        }
    }
    if (st->reg_count >= OCC_IR_MAX_REGS) return -1;
    strncpy(st->reg_names[st->reg_count], name, 31);
    st->reg_names[st->reg_count][31] = '\0';
    *out_idx = st->reg_count++;
    return 0;
}

static int find_reg(const sym_table_t* st, const char* name, uint32_t* out_idx) {
    uint32_t i;
    for (i = 0; i < st->reg_count; ++i) {
        if (strcmp(st->reg_names[i], name) == 0) {
            *out_idx = i;
            return 0;
        }
    }
    return -1;
}

static char* trim(char* s) {
    size_t len;
    while (*s && isspace((unsigned char)*s)) s++;
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

static int tokenize(char* line, char* tok[], int max_tok) {
    int n = 0;
    char* p = line;
    while (*p && n < max_tok) {
        while (*p && (isspace((unsigned char)*p) || *p == ',' || *p == '=')) p++;
        if (!*p) break;
        tok[n++] = p;
        while (*p && !isspace((unsigned char)*p) && *p != ',' && *p != '=') p++;
        if (*p) *p++ = '\0';
    }
    return n;
}

occ_status_t occ_ir_parse_text(const char* text, size_t size, occ_ir_module_t* out_mod) {
    char* copy;
    char* line;
    char* next_line;
    int saw_header = 0;
    occ_ir_kernel_t* cur = NULL;
    sym_table_t syms;

    if (!text || size == 0 || !out_mod) return OCC_ERROR_INVALID_ARG;
    memset(out_mod, 0, sizeof(*out_mod));
    memset(&syms, 0, sizeof(syms));

    copy = (char*)malloc(size + 1);
    if (!copy) return OCC_ERROR_OUT_OF_MEMORY;
    memcpy(copy, text, size);
    copy[size] = '\0';

    line = copy;
    while (line && *line) {
        char* nl = strchr(line, '\n');
        char* comment;
        char* t;
        char* tok[8];
        int nt;

        if (nl) {
            *nl = '\0';
            next_line = nl + 1;
        } else {
            next_line = NULL;
        }

        comment = strchr(line, '#');
        if (comment) *comment = '\0';
        comment = strstr(line, "//");
        if (comment) *comment = '\0';

        t = trim(line);
        if (!*t) { line = next_line; continue; }

        if (!saw_header) {
            if (strcmp(t, "OCC_IR_V1") != 0) {
                free(copy);
                return OCC_ERROR_INVALID_ARG;
            }
            saw_header = 1;
            line = next_line;
            continue;
        }

        if (!cur) {
            if (strncmp(t, "KERNEL ", 7) == 0) {
                char* lp = strchr(t + 7, '(');
                char* rp = strchr(t + 7, ')');
                char* name_str;
                char* params_str;
                if (!lp || !rp || rp < lp || out_mod->kernel_count >= OCC_IR_MAX_KERNELS) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
                *lp = '\0';
                *rp = '\0';
                name_str = trim(t + 7);
                params_str = lp + 1;
                cur = &out_mod->kernels[out_mod->kernel_count];
                memset(cur, 0, sizeof(*cur));
                memset(&syms, 0, sizeof(syms));
                strncpy(cur->name, name_str, sizeof(cur->name) - 1);
                {
                    char* p = params_str;
                    while (*p) {
                        char* comma = strchr(p, ',');
                        char* pname;
                        if (comma) *comma = '\0';
                        pname = trim(p);
                        if (*pname) {
                            if (cur->param_count >= OCC_IR_MAX_PARAMS) {
                                free(copy);
                                return OCC_ERROR_INVALID_ARG;
                            }
                            strncpy(cur->param_names[cur->param_count], pname, 31);
                            cur->param_count++;
                        }
                        if (!comma) break;
                        p = comma + 1;
                    }
                }
                line = next_line;
                continue;
            }
            free(copy);
            return OCC_ERROR_INVALID_ARG;
        }

        if (strcmp(t, "END") == 0) {
            out_mod->kernel_count++;
            cur = NULL;
            line = next_line;
            continue;
        }

        if (cur->instr_count >= OCC_IR_MAX_INSTRS) {
            free(copy);
            return OCC_ERROR_INVALID_ARG;
        }

        nt = tokenize(t, tok, 8);
        if (nt <= 0) { line = next_line; continue; }

        {
            occ_ir_instr_t ins;
            memset(&ins, 0, sizeof(ins));

            if (strcmp(tok[0], "LET") == 0 && nt >= 3) {
                ins.op = OCC_OP_LET_BUILTIN;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0) { free(copy); return OCC_ERROR_INVALID_ARG; }
                if (strcmp(tok[2], "GLOBAL_ID_X") == 0)      ins.src0 = OCC_BUILTIN_GLOBAL_ID_X;
                else if (strcmp(tok[2], "GLOBAL_ID_Y") == 0) ins.src0 = OCC_BUILTIN_GLOBAL_ID_Y;
                else if (strcmp(tok[2], "BLOCK_ID_X") == 0)  ins.src0 = OCC_BUILTIN_BLOCK_ID_X;
                else if (strcmp(tok[2], "THREAD_ID_X") == 0) ins.src0 = OCC_BUILTIN_THREAD_ID_X;
                else if (strcmp(tok[2], "BLOCK_DIM_X") == 0) ins.src0 = OCC_BUILTIN_BLOCK_DIM_X;
                else { free(copy); return OCC_ERROR_INVALID_ARG; }
            } else if (strcmp(tok[0], "CONST_F32") == 0 && nt >= 3) {
                ins.op = OCC_OP_CONST_F32;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0) { free(copy); return OCC_ERROR_INVALID_ARG; }
                ins.imm_f32 = (float)strtod(tok[2], NULL);
            } else if (strcmp(tok[0], "CONST_U32") == 0 && nt >= 3) {
                ins.op = OCC_OP_CONST_U32;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0) { free(copy); return OCC_ERROR_INVALID_ARG; }
                ins.imm_u32 = (uint32_t)strtoul(tok[2], NULL, 10);
            } else if (strcmp(tok[0], "IF_GE") == 0 && nt >= 4 && strcmp(tok[3], "RET") == 0) {
                int p_idx;
                ins.op = OCC_OP_IF_GE_RET;
                if (find_reg(&syms, tok[1], &ins.src0) != 0) { free(copy); return OCC_ERROR_INVALID_ARG; }
                p_idx = find_param(cur, tok[2]);
                if (p_idx >= 0) {
                    ins.src1 = (uint32_t)p_idx;
                    ins.flags = 1u;
                } else if (find_reg(&syms, tok[2], &ins.src1) == 0) {
                    ins.flags = 0u;
                } else {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
            } else if (strcmp(tok[0], "LOAD") == 0 && nt >= 4) {
                int p_idx = find_param(cur, tok[2]);
                ins.op = OCC_OP_LOAD;
                if (p_idx < 0 ||
                    get_or_add_reg(&syms, tok[1], &ins.dst) != 0 ||
                    find_reg(&syms, tok[3], &ins.src1) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
                ins.src0 = (uint32_t)p_idx;
            } else if (strcmp(tok[0], "STORE") == 0 && nt >= 4) {
                int p_idx = find_param(cur, tok[1]);
                ins.op = OCC_OP_STORE;
                if (p_idx < 0 ||
                    find_reg(&syms, tok[2], &ins.src1) != 0 ||
                    find_reg(&syms, tok[3], &ins.src2) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
                ins.src0 = (uint32_t)p_idx;
            } else if ((strcmp(tok[0], "ADD") == 0 || strcmp(tok[0], "SUB") == 0 ||
                        strcmp(tok[0], "MUL") == 0 || strcmp(tok[0], "DIV") == 0) && nt >= 4) {
                if (strcmp(tok[0], "ADD") == 0)      ins.op = OCC_OP_ADD;
                else if (strcmp(tok[0], "SUB") == 0) ins.op = OCC_OP_SUB;
                else if (strcmp(tok[0], "MUL") == 0) ins.op = OCC_OP_MUL;
                else                                 ins.op = OCC_OP_DIV;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0 ||
                    find_reg(&syms, tok[2], &ins.src0) != 0 ||
                    find_reg(&syms, tok[3], &ins.src1) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
            } else if (strcmp(tok[0], "FMA") == 0 && nt >= 5) {
                ins.op = OCC_OP_FMA;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0 ||
                    find_reg(&syms, tok[2], &ins.src0) != 0 ||
                    find_reg(&syms, tok[3], &ins.src1) != 0 ||
                    find_reg(&syms, tok[4], &ins.src2) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
            } else if (strcmp(tok[0], "RELU") == 0 && nt >= 3) {
                ins.op = OCC_OP_RELU;
                if (get_or_add_reg(&syms, tok[1], &ins.dst) != 0 ||
                    find_reg(&syms, tok[2], &ins.src0) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
            } else if (strcmp(tok[0], "SCALE") == 0 && nt >= 4) {
                int p_idx = find_param(cur, tok[3]);
                ins.op = OCC_OP_SCALE;
                if (p_idx < 0 ||
                    get_or_add_reg(&syms, tok[1], &ins.dst) != 0 ||
                    find_reg(&syms, tok[2], &ins.src0) != 0) {
                    free(copy);
                    return OCC_ERROR_INVALID_ARG;
                }
                ins.src1 = (uint32_t)p_idx;
            } else {
                free(copy);
                return OCC_ERROR_INVALID_ARG;
            }

            cur->instrs[cur->instr_count++] = ins;
        }

        line = next_line;
    }

    free(copy);
    if (!saw_header || cur != NULL || out_mod->kernel_count == 0) {
        return OCC_ERROR_INVALID_ARG;
    }
    return OCC_SUCCESS;
}

static int append_fmt(char** buf, size_t* len, size_t* cap, const char* s) {
    size_t add = strlen(s);
    if (*len + add + 1 > *cap) {
        size_t new_cap = (*cap == 0) ? 1024 : (*cap * 2);
        char* next;
        while (new_cap < *len + add + 1) new_cap *= 2;
        next = (char*)realloc(*buf, new_cap);
        if (!next) return -1;
        *buf = next;
        *cap = new_cap;
    }
    memcpy(*buf + *len, s, add);
    *len += add;
    (*buf)[*len] = '\0';
    return 0;
}

static const char* builtin_name(uint32_t b) {
    switch (b) {
        case OCC_BUILTIN_GLOBAL_ID_X: return "GLOBAL_ID_X";
        case OCC_BUILTIN_GLOBAL_ID_Y: return "GLOBAL_ID_Y";
        case OCC_BUILTIN_BLOCK_ID_X:  return "BLOCK_ID_X";
        case OCC_BUILTIN_THREAD_ID_X: return "THREAD_ID_X";
        case OCC_BUILTIN_BLOCK_DIM_X: return "BLOCK_DIM_X";
        default: return "GLOBAL_ID_X";
    }
}

occ_status_t occ_ir_format_text(const occ_ir_module_t* mod, char** out_text, size_t* out_size) {
    char* buf = NULL;
    size_t len = 0, cap = 0;
    uint32_t ki, ii, pi;
    char tmp[256];

    if (!mod || !out_text || !out_size) return OCC_ERROR_INVALID_ARG;
    if (append_fmt(&buf, &len, &cap, "OCC_IR_V1\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }

    for (ki = 0; ki < mod->kernel_count; ++ki) {
        const occ_ir_kernel_t* k = &mod->kernels[ki];
        snprintf(tmp, sizeof(tmp), "KERNEL %s(", k->name);
        if (append_fmt(&buf, &len, &cap, tmp) != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        for (pi = 0; pi < k->param_count; ++pi) {
            if (pi > 0 && append_fmt(&buf, &len, &cap, ", ") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
            if (append_fmt(&buf, &len, &cap, k->param_names[pi]) != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        }
        if (append_fmt(&buf, &len, &cap, ")\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }

        for (ii = 0; ii < k->instr_count; ++ii) {
            const occ_ir_instr_t* ins = &k->instrs[ii];
            switch (ins->op) {
                case OCC_OP_LET_BUILTIN:
                    snprintf(tmp, sizeof(tmp), "  LET r%u = %s\n", ins->dst, builtin_name(ins->src0));
                    break;
                case OCC_OP_CONST_F32:
                    snprintf(tmp, sizeof(tmp), "  CONST_F32 r%u %g\n", ins->dst, (double)ins->imm_f32);
                    break;
                case OCC_OP_CONST_U32:
                    snprintf(tmp, sizeof(tmp), "  CONST_U32 r%u %u\n", ins->dst, ins->imm_u32);
                    break;
                case OCC_OP_IF_GE_RET:
                    if (ins->flags & 1u) {
                        snprintf(tmp, sizeof(tmp), "  IF_GE r%u %s RET\n", ins->src0, k->param_names[ins->src1]);
                    } else {
                        snprintf(tmp, sizeof(tmp), "  IF_GE r%u r%u RET\n", ins->src0, ins->src1);
                    }
                    break;
                case OCC_OP_LOAD:
                    snprintf(tmp, sizeof(tmp), "  LOAD r%u %s r%u\n", ins->dst, k->param_names[ins->src0], ins->src1);
                    break;
                case OCC_OP_STORE:
                    snprintf(tmp, sizeof(tmp), "  STORE %s r%u r%u\n", k->param_names[ins->src0], ins->src1, ins->src2);
                    break;
                case OCC_OP_ADD:
                    snprintf(tmp, sizeof(tmp), "  ADD r%u r%u r%u\n", ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_SUB:
                    snprintf(tmp, sizeof(tmp), "  SUB r%u r%u r%u\n", ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_MUL:
                    snprintf(tmp, sizeof(tmp), "  MUL r%u r%u r%u\n", ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_DIV:
                    snprintf(tmp, sizeof(tmp), "  DIV r%u r%u r%u\n", ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_FMA:
                    snprintf(tmp, sizeof(tmp), "  FMA r%u r%u r%u r%u\n", ins->dst, ins->src0, ins->src1, ins->src2);
                    break;
                case OCC_OP_RELU:
                    snprintf(tmp, sizeof(tmp), "  RELU r%u r%u\n", ins->dst, ins->src0);
                    break;
                case OCC_OP_SCALE:
                    snprintf(tmp, sizeof(tmp), "  SCALE r%u r%u %s\n", ins->dst, ins->src0, k->param_names[ins->src1]);
                    break;
                default:
                    tmp[0] = '\0';
                    break;
            }
            if (tmp[0] && append_fmt(&buf, &len, &cap, tmp) != 0) {
                free(buf);
                return OCC_ERROR_OUT_OF_MEMORY;
            }
        }
        if (append_fmt(&buf, &len, &cap, "END\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
    }

    *out_text = buf;
    *out_size = len;
    return OCC_SUCCESS;
}

occ_status_t occ_pir_encode(const occ_ir_module_t* mod, uint8_t** out_bytes, size_t* out_size) {
    uint32_t magic = OCC_PIR_MAGIC;
    uint32_t ver = OCC_PIR_VERSION;
    size_t total;
    uint8_t* buf;
    size_t off = 0;

    if (!mod || !out_bytes || !out_size) return OCC_ERROR_INVALID_ARG;
    total = 12 + sizeof(*mod);
    buf = (uint8_t*)malloc(total);
    if (!buf) return OCC_ERROR_OUT_OF_MEMORY;
    memcpy(buf + off, &magic, 4); off += 4;
    memcpy(buf + off, &ver, 4);   off += 4;
    memcpy(buf + off, &mod->kernel_count, 4); off += 4;
    memcpy(buf + off, mod, sizeof(*mod));
    *out_bytes = buf;
    *out_size = total;
    return OCC_SUCCESS;
}

occ_status_t occ_pir_decode(const uint8_t* bytes, size_t size, occ_ir_module_t* out_mod) {
    uint32_t magic = 0, ver = 0, kcount = 0;
    if (!bytes || !out_mod) return OCC_ERROR_INVALID_ARG;
    if (size != 12 + sizeof(*out_mod)) return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
    memcpy(&magic, bytes, 4);
    memcpy(&ver, bytes + 4, 4);
    memcpy(&kcount, bytes + 8, 4);
    if (magic != OCC_PIR_MAGIC || ver != OCC_PIR_VERSION || kcount == 0 || kcount > OCC_IR_MAX_KERNELS) {
        return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
    }
    memcpy(out_mod, bytes + 12, sizeof(*out_mod));
    if (out_mod->kernel_count != kcount) return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
    return OCC_SUCCESS;
}

uint32_t occ_ir_pass_fuse_fma_mod(occ_ir_module_t* mod) {
    uint32_t fused = 0;
    uint32_t ki;
    if (!mod) return 0;
    for (ki = 0; ki < mod->kernel_count; ++ki) {
        occ_ir_kernel_t* k = &mod->kernels[ki];
        occ_ir_instr_t out_ins[OCC_IR_MAX_INSTRS];
        uint32_t out_n = 0;
        uint32_t i = 0;
        while (i < k->instr_count) {
            if (i + 1 < k->instr_count &&
                k->instrs[i].op == OCC_OP_MUL &&
                k->instrs[i + 1].op == OCC_OP_ADD) {
                const occ_ir_instr_t* m = &k->instrs[i];
                const occ_ir_instr_t* a = &k->instrs[i + 1];
                if (a->src0 == m->dst || a->src1 == m->dst) {
                    occ_ir_instr_t fma;
                    memset(&fma, 0, sizeof(fma));
                    fma.op = OCC_OP_FMA;
                    fma.dst = a->dst;
                    fma.src0 = m->src0;
                    fma.src1 = m->src1;
                    fma.src2 = (a->src0 == m->dst) ? a->src1 : a->src0;
                    out_ins[out_n++] = fma;
                    fused++;
                    i += 2;
                    continue;
                }
            }
            out_ins[out_n++] = k->instrs[i++];
        }
        memcpy(k->instrs, out_ins, out_n * sizeof(occ_ir_instr_t));
        k->instr_count = out_n;
    }
    return fused;
}

occ_status_t occ_ir_emit_mlir_text(const occ_ir_module_t* mod, char** out_text, size_t* out_size) {
    char* buf = NULL;
    size_t len = 0, cap = 0;
    uint32_t ki, ii, pi;
    char tmp[256];

    if (!mod || !out_text || !out_size) return OCC_ERROR_INVALID_ARG;
    if (append_fmt(&buf, &len, &cap, "module attributes {occ.version = \"1.0\"} {\n") != 0) {
        free(buf); return OCC_ERROR_OUT_OF_MEMORY;
    }

    for (ki = 0; ki < mod->kernel_count; ++ki) {
        const occ_ir_kernel_t* k = &mod->kernels[ki];
        snprintf(tmp, sizeof(tmp), "  func.func @%s(", k->name);
        if (append_fmt(&buf, &len, &cap, tmp) != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        for (pi = 0; pi < k->param_count; ++pi) {
            if (pi > 0 && append_fmt(&buf, &len, &cap, ", ") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
            snprintf(tmp, sizeof(tmp), "%%%s: !occ.arg", k->param_names[pi]);
            if (append_fmt(&buf, &len, &cap, tmp) != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        }
        if (append_fmt(&buf, &len, &cap, ") {\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        for (ii = 0; ii < k->instr_count; ++ii) {
            const occ_ir_instr_t* ins = &k->instrs[ii];
            switch (ins->op) {
                case OCC_OP_LET_BUILTIN:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = gpu.global_id x : index\n", ins->dst);
                    break;
                case OCC_OP_LOAD:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = memref.load %%%s[%%r%u] : memref<?xf32>\n",
                             ins->dst, k->param_names[ins->src0], ins->src1);
                    break;
                case OCC_OP_STORE:
                    snprintf(tmp, sizeof(tmp), "    memref.store %%r%u, %%%s[%%r%u] : memref<?xf32>\n",
                             ins->src2, k->param_names[ins->src0], ins->src1);
                    break;
                case OCC_OP_ADD:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = arith.addf %%r%u, %%r%u : f32\n",
                             ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_MUL:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = arith.mulf %%r%u, %%r%u : f32\n",
                             ins->dst, ins->src0, ins->src1);
                    break;
                case OCC_OP_FMA:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = math.fma %%r%u, %%r%u, %%r%u : f32\n",
                             ins->dst, ins->src0, ins->src1, ins->src2);
                    break;
                case OCC_OP_RELU:
                    snprintf(tmp, sizeof(tmp), "    %%r%u = arith.maximumf %%r%u, %%c0_f32 : f32\n",
                             ins->dst, ins->src0);
                    break;
                default:
                    snprintf(tmp, sizeof(tmp), "    // occ.op %u\n", ins->op);
                    break;
            }
            if (append_fmt(&buf, &len, &cap, tmp) != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
        }
        if (append_fmt(&buf, &len, &cap, "    return\n  }\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }
    }
    if (append_fmt(&buf, &len, &cap, "}\n") != 0) { free(buf); return OCC_ERROR_OUT_OF_MEMORY; }

    *out_text = buf;
    *out_size = len;
    return OCC_SUCCESS;
}

const occ_ir_kernel_t* occ_ir_find_kernel(const occ_ir_module_t* mod, const char* name) {
    uint32_t i;
    if (!mod || !name) return NULL;
    for (i = 0; i < mod->kernel_count; ++i) {
        if (strcmp(mod->kernels[i].name, name) == 0) return &mod->kernels[i];
    }
    return NULL;
}

occ_status_t occ_ir_execute_kernel(const occ_ir_kernel_t* kernel,
                                   occ_launch_config_t cfg,
                                   void** kernel_args,
                                   size_t arg_count) {
    uint32_t gz, gy, gx, bz, by, bx;
    if (!kernel) return OCC_ERROR_INVALID_ARG;
    if (arg_count < kernel->param_count) return OCC_ERROR_INVALID_ARG;
    if (kernel->param_count > 0 && !kernel_args) return OCC_ERROR_INVALID_ARG;

    for (gz = 0; gz < cfg.grid_z; ++gz) {
        for (gy = 0; gy < cfg.grid_y; ++gy) {
            for (gx = 0; gx < cfg.grid_x; ++gx) {
                for (bz = 0; bz < cfg.block_z; ++bz) {
                    for (by = 0; by < cfg.block_y; ++by) {
                        for (bx = 0; bx < cfg.block_x; ++bx) {
                            float f_regs[OCC_IR_MAX_REGS];
                            uint32_t u_regs[OCC_IR_MAX_REGS];
                            uint32_t ii;
                            memset(f_regs, 0, sizeof(f_regs));
                            memset(u_regs, 0, sizeof(u_regs));

                            for (ii = 0; ii < kernel->instr_count; ++ii) {
                                const occ_ir_instr_t* ins = &kernel->instrs[ii];
                                switch (ins->op) {
                                    case OCC_OP_LET_BUILTIN:
                                        if (ins->src0 == OCC_BUILTIN_GLOBAL_ID_X) {
                                            u_regs[ins->dst] = gx * cfg.block_x + bx;
                                        } else if (ins->src0 == OCC_BUILTIN_GLOBAL_ID_Y) {
                                            u_regs[ins->dst] = gy * cfg.block_y + by;
                                        } else if (ins->src0 == OCC_BUILTIN_BLOCK_ID_X) {
                                            u_regs[ins->dst] = gx;
                                        } else if (ins->src0 == OCC_BUILTIN_THREAD_ID_X) {
                                            u_regs[ins->dst] = bx;
                                        } else if (ins->src0 == OCC_BUILTIN_BLOCK_DIM_X) {
                                            u_regs[ins->dst] = cfg.block_x;
                                        }
                                        break;
                                    case OCC_OP_CONST_F32:
                                        f_regs[ins->dst] = ins->imm_f32;
                                        break;
                                    case OCC_OP_CONST_U32:
                                        u_regs[ins->dst] = ins->imm_u32;
                                        break;
                                    case OCC_OP_IF_GE_RET: {
                                        uint32_t lhs = u_regs[ins->src0];
                                        uint32_t rhs = (ins->flags & 1u)
                                            ? *(const uint32_t*)kernel_args[ins->src1]
                                            : u_regs[ins->src1];
                                        if (lhs >= rhs) ii = kernel->instr_count; /* exit work-item */
                                        break;
                                    }
                                    case OCC_OP_LOAD: {
                                        float* ptr = *(float**)kernel_args[ins->src0];
                                        uint32_t idx = u_regs[ins->src1];
                                        if (!ptr) return OCC_ERROR_INVALID_ARG;
                                        f_regs[ins->dst] = ptr[idx];
                                        break;
                                    }
                                    case OCC_OP_STORE: {
                                        float* ptr = *(float**)kernel_args[ins->src0];
                                        uint32_t idx = u_regs[ins->src1];
                                        if (!ptr) return OCC_ERROR_INVALID_ARG;
                                        ptr[idx] = f_regs[ins->src2];
                                        break;
                                    }
                                    case OCC_OP_ADD:
                                        f_regs[ins->dst] = f_regs[ins->src0] + f_regs[ins->src1];
                                        break;
                                    case OCC_OP_SUB:
                                        f_regs[ins->dst] = f_regs[ins->src0] - f_regs[ins->src1];
                                        break;
                                    case OCC_OP_MUL:
                                        f_regs[ins->dst] = f_regs[ins->src0] * f_regs[ins->src1];
                                        break;
                                    case OCC_OP_DIV:
                                        f_regs[ins->dst] = (f_regs[ins->src1] != 0.0f)
                                            ? (f_regs[ins->src0] / f_regs[ins->src1])
                                            : 0.0f;
                                        break;
                                    case OCC_OP_FMA:
                                        f_regs[ins->dst] = f_regs[ins->src0] * f_regs[ins->src1] + f_regs[ins->src2];
                                        break;
                                    case OCC_OP_RELU:
                                        f_regs[ins->dst] = (f_regs[ins->src0] > 0.0f) ? f_regs[ins->src0] : 0.0f;
                                        break;
                                    case OCC_OP_SCALE: {
                                        float s = *(const float*)kernel_args[ins->src1];
                                        f_regs[ins->dst] = f_regs[ins->src0] * s;
                                        break;
                                    }
                                    default:
                                        break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return OCC_SUCCESS;
}

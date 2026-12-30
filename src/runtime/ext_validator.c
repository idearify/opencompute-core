#include "occ/occ_ext.h"

OCC_API occ_status_t occ_validate_ext_chain(const occ_ext_header_t* p_next,
                                            const uint32_t* supported_types,
                                            size_t supported_count) {
    const occ_ext_header_t* cur = p_next;
    uint32_t depth = 0;

    while (cur != NULL) {
        size_t i;
        int found = 0;
        if (++depth > OCC_EXT_CHAIN_MAX_DEPTH) {
            return OCC_ERROR_INVALID_ARG;
        }
        if (cur->struct_type == 0) {
            return OCC_ERROR_INVALID_ARG;
        }
        for (i = 0; i < supported_count; ++i) {
            if (supported_types[i] == cur->struct_type) {
                found = 1;
                break;
            }
        }
        if (!found && cur->required != 0) {
            return OCC_ERROR_UNSUPPORTED;
        }
        cur = cur->p_next;
    }
    return OCC_SUCCESS;
}

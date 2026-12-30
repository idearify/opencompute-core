#include "occ/occ.h"

OCC_API occ_status_t occ_module_load_bundle(occ_device_handle device, const occ_payload_desc_t* payloads,
                                            size_t payload_count, occ_module_handle* out_module,
                                            size_t* out_selected_index) {
    size_t i;
    if (!device || !payloads || payload_count == 0 || !out_module) {
        return OCC_ERROR_INVALID_ARG;
    }
    for (i = 0; i < payload_count; ++i) {
        occ_module_handle mod = NULL;
        occ_status_t st = occ_module_load_payload(device, &payloads[i], &mod);
        if (st == OCC_SUCCESS) {
            *out_module = mod;
            if (out_selected_index) *out_selected_index = i;
            return OCC_SUCCESS;
        }
        if (st != OCC_ERROR_INCOMPATIBLE_PAYLOAD) {
            return st;
        }
    }
    return OCC_ERROR_INCOMPATIBLE_PAYLOAD;
}

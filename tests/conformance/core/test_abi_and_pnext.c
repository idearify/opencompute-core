#include "occ/occ.h"
#include "occ/occ_ext.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char* kSimpleIR =
    "OCC_IR_V1\n"
    "KERNEL noop(a, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "END\n";

int main(void) {
    uint32_t count = 0;
    occ_device_handle dev = NULL;
    occ_module_handle mod = NULL;

    /* Advisory unknown extension MUST succeed */
    occ_ext_header_t advisory_ext = { 0x70001234u, 0u, NULL };
    assert(occ_init(&advisory_ext, &count) == OCC_SUCCESS && count >= 1);
    occ_shutdown();

    /* Required unknown extension MUST fail with OCC_ERROR_UNSUPPORTED */
    occ_ext_header_t required_ext = { 0x70009999u, 1u, NULL };
    assert(occ_init(&required_ext, &count) == OCC_ERROR_UNSUPPORTED);

    /* Chained advisory -> required unknown extension MUST fail */
    occ_ext_header_t chain_head = { 0x70001234u, 0u, &required_ext };
    assert(occ_init(&chain_head, &count) == OCC_ERROR_UNSUPPORTED);

    /* Cycle / depth guard */
    occ_ext_header_t self_cycle;
    self_cycle.struct_type = OCC_EXT_TYPE_PAYLOAD_HINT;
    self_cycle.required = 0u;
    self_cycle.p_next = &self_cycle;
    assert(occ_init(&self_cycle, &count) == OCC_ERROR_INVALID_ARG);

    /* Normal init + payload p_next checks */
    assert(occ_init(NULL, &count) == OCC_SUCCESS);
    assert(occ_device_create(0, &dev) == OCC_SUCCESS);

    {
        occ_payload_desc_t p_adv = { "occ.ir.v1", kSimpleIR, strlen(kSimpleIR), &advisory_ext };
        occ_payload_desc_t p_req = { "occ.ir.v1", kSimpleIR, strlen(kSimpleIR), &required_ext };
        assert(occ_module_load_payload(dev, &p_adv, &mod) == OCC_SUCCESS);
        occ_module_destroy(mod);
        assert(occ_module_load_payload(dev, &p_req, &mod) == OCC_ERROR_UNSUPPORTED);
    }

    /* NULL argument guards */
    assert(occ_malloc(NULL, 64, NULL) == OCC_ERROR_INVALID_ARG);
    assert(occ_stream_synchronize(NULL) == OCC_ERROR_INVALID_ARG);
    assert(occ_module_load_payload(dev, NULL, &mod) == OCC_ERROR_INVALID_ARG);

    assert(strcmp(occ_status_string(OCC_SUCCESS), "OCC_SUCCESS") == 0);
    assert(strcmp(occ_status_string(OCC_ERROR_INCOMPATIBLE_PAYLOAD), "OCC_ERROR_INCOMPATIBLE_PAYLOAD") == 0);

    occ_device_destroy(dev);
    occ_shutdown();

    printf("test_abi_and_pnext PASSED\n");
    return 0;
}

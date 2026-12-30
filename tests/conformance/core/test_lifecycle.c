#include "occ/occ.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint32_t count = 0;
    occ_status_t st;
    occ_device_info_t info;
    occ_device_handle dev = NULL;
    uint32_t i;
    int saw_ref = 0, saw_pir = 0;

    /* Invalid NULL arg check */
    assert(occ_init(NULL, NULL) == OCC_ERROR_INVALID_ARG);

    /* Manifest-driven discovery should find both ref_cpu and portable_ir */
    st = occ_init(NULL, &count);
    assert(st == OCC_SUCCESS);
    assert(count >= 2);
    printf("Discovered %u manifest-registered OCC device(s)\n", count);

    for (i = 0; i < count; ++i) {
        memset(&info, 0, sizeof(info));
        assert(occ_device_get_info(i, &info) == OCC_SUCCESS);
        printf("  [%u] provider=%s tag=%s abi=%u\n",
               i, info.provider_id, info.implementation_tag, info.abi_version);
        assert(info.abi_version == 1);
        if (strcmp(info.provider_id, "occ.ref_cpu") == 0) saw_ref = 1;
        if (strcmp(info.provider_id, "occ.portable_ir") == 0) saw_pir = 1;
    }
    assert(saw_ref && saw_pir);

    /* Out-of-range device index */
    assert(occ_device_get_info(count + 10, &info) == OCC_ERROR_INVALID_ARG);
    assert(occ_device_create(count + 10, &dev) == OCC_ERROR_INVALID_ARG);

    /* Clean create/destroy + NULL destroy safety */
    assert(occ_device_create(0, &dev) == OCC_SUCCESS);
    assert(dev != NULL);
    occ_device_destroy(dev);
    occ_device_destroy(NULL);

    /* Shutdown & clean re-init */
    occ_shutdown();
    count = 0;
    assert(occ_init(NULL, &count) == OCC_SUCCESS);
    assert(count >= 2);
    occ_shutdown();

    printf("test_lifecycle PASSED\n");
    return 0;
}

#include "occ/occ_ext.h"
#include <stdlib.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <time.h>
#endif

struct occ_event_t {
    occ_device_handle device;
    occ_stream_handle last_stream;
    uint64_t timestamp_ns;
    int recorded;
};

static uint64_t now_ns(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER counter;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&counter);
    return (uint64_t)((double)counter.QuadPart * 1e9 / (double)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

OCC_API occ_status_t occ_event_create(occ_device_handle device, occ_event_handle* out_event) {
    struct occ_event_t* ev;
    if (!device || !out_event) return OCC_ERROR_INVALID_ARG;
    ev = (struct occ_event_t*)calloc(1, sizeof(*ev));
    if (!ev) return OCC_ERROR_OUT_OF_MEMORY;
    ev->device = device;
    *out_event = ev;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_event_record(occ_event_handle event, occ_stream_handle stream) {
    occ_status_t st;
    if (!event || !stream) return OCC_ERROR_INVALID_ARG;
    st = occ_stream_synchronize(stream);
    if (st != OCC_SUCCESS) return st;
    event->last_stream = stream;
    event->timestamp_ns = now_ns();
    event->recorded = 1;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_event_synchronize(occ_event_handle event) {
    if (!event) return OCC_ERROR_INVALID_ARG;
    if (!event->recorded) return OCC_ERROR_INVALID_ARG;
    if (event->last_stream) {
        return occ_stream_synchronize(event->last_stream);
    }
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_event_elapsed_ms(occ_event_handle start_event, occ_event_handle end_event,
                                          double* out_ms) {
    if (!start_event || !end_event || !out_ms) return OCC_ERROR_INVALID_ARG;
    if (!start_event->recorded || !end_event->recorded) return OCC_ERROR_INVALID_ARG;
    if (end_event->timestamp_ns >= start_event->timestamp_ns) {
        *out_ms = (double)(end_event->timestamp_ns - start_event->timestamp_ns) / 1e6;
    } else {
        *out_ms = 0.0;
    }
    return OCC_SUCCESS;
}

OCC_API void occ_event_destroy(occ_event_handle event) {
    free(event);
}

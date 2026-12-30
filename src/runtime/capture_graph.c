#include "occ/occ_ext.h"
#include <stdlib.h>
#include <string.h>

typedef struct graph_node_t {
    occ_kernel_handle kernel;
    occ_launch_config_t cfg;
    void** args;
    size_t arg_count;
    struct graph_node_t* next;
} graph_node_t;

struct occ_graph_t {
    occ_device_handle device;
    graph_node_t* head;
    graph_node_t* tail;
    int finalized;
};

OCC_API occ_status_t occ_graph_begin_capture(occ_device_handle device, occ_graph_handle* out_graph) {
    struct occ_graph_t* g;
    if (!device || !out_graph) return OCC_ERROR_INVALID_ARG;
    g = (struct occ_graph_t*)calloc(1, sizeof(*g));
    if (!g) return OCC_ERROR_OUT_OF_MEMORY;
    g->device = device;
    *out_graph = g;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_graph_add_launch(occ_graph_handle graph, occ_kernel_handle kernel,
                                          occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    graph_node_t* node;
    if (!graph || !kernel || graph->finalized) return OCC_ERROR_INVALID_ARG;
    node = (graph_node_t*)calloc(1, sizeof(*node));
    if (!node) return OCC_ERROR_OUT_OF_MEMORY;
    node->kernel = kernel;
    node->cfg = cfg;
    node->cfg.p_next = NULL;
    node->arg_count = arg_count;
    if (arg_count > 0 && kernel_args) {
        node->args = (void**)malloc(arg_count * sizeof(void*));
        if (!node->args) {
            free(node);
            return OCC_ERROR_OUT_OF_MEMORY;
        }
        memcpy(node->args, kernel_args, arg_count * sizeof(void*));
    }
    if (!graph->head) {
        graph->head = node;
        graph->tail = node;
    } else {
        graph->tail->next = node;
        graph->tail = node;
    }
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_graph_end_capture(occ_graph_handle graph) {
    if (!graph) return OCC_ERROR_INVALID_ARG;
    graph->finalized = 1;
    return OCC_SUCCESS;
}

OCC_API occ_status_t occ_graph_launch(occ_graph_handle graph, occ_stream_handle stream) {
    graph_node_t* cur;
    if (!graph || !stream || !graph->finalized) return OCC_ERROR_INVALID_ARG;
    for (cur = graph->head; cur != NULL; cur = cur->next) {
        occ_status_t st = occ_launch_kernel(stream, cur->kernel, cur->cfg, cur->args, cur->arg_count);
        if (st != OCC_SUCCESS) return st;
    }
    return OCC_SUCCESS;
}

OCC_API void occ_graph_destroy(occ_graph_handle graph) {
    graph_node_t* cur;
    if (!graph) return;
    cur = graph->head;
    while (cur) {
        graph_node_t* next = cur->next;
        free(cur->args);
        free(cur);
        cur = next;
    }
    free(graph);
}

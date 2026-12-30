#pragma once

#include "occ/occ.h"
#include "occ/occ_ext.h"
#include "occ/occ_plugin.h"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace occ {

class Error : public std::runtime_error {
public:
    explicit Error(occ_status_t st, const char* context = nullptr)
        : std::runtime_error(format_message(st, context)), status_(st) {}

    occ_status_t status() const noexcept { return status_; }

private:
    occ_status_t status_;

    static std::string format_message(occ_status_t st, const char* ctx) {
        std::string msg = "OCC error: ";
        msg += occ_status_string(st);
        msg += " (" + std::to_string(static_cast<int>(st)) + ")";
        if (ctx) {
            msg += " in ";
            msg += ctx;
        }
        return msg;
    }
};

inline void check(occ_status_t st, const char* context = nullptr) {
    if (st != OCC_SUCCESS) {
        throw Error(st, context);
    }
}

class Runtime {
public:
    explicit Runtime(const occ_ext_header_t* p_next = nullptr) {
        check(occ_init(p_next, &device_count_), "occ_init");
    }
    ~Runtime() { occ_shutdown(); }

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    uint32_t device_count() const noexcept { return device_count_; }

    occ_device_info_t device_info(uint32_t index) const {
        occ_device_info_t info{};
        check(occ_device_get_info(index, &info), "occ_device_get_info");
        return info;
    }

    uint32_t query_extension(uint32_t device_index, const char* ext_name) const {
        uint32_t ver = 0;
        occ_status_t st = occ_query_extension(device_index, ext_name, &ver);
        if (st == OCC_ERROR_UNSUPPORTED) return 0;
        check(st, "occ_query_extension");
        return ver;
    }

private:
    uint32_t device_count_ = 0;
};

class Device {
public:
    explicit Device(uint32_t idx = 0) {
        check(occ_device_create(idx, &handle_), "occ_device_create");
    }
    ~Device() {
        if (handle_) occ_device_destroy(handle_);
    }

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    Device(Device&& o) noexcept : handle_(std::exchange(o.handle_, nullptr)) {}
    Device& operator=(Device&& o) noexcept {
        if (this != &o) {
            if (handle_) occ_device_destroy(handle_);
            handle_ = std::exchange(o.handle_, nullptr);
        }
        return *this;
    }

    template <typename TableT>
    const TableT* acquire_table(const char* table_name, uint32_t min_version = 1,
                                const occ_ext_header_t* p_next = nullptr) const {
        void* raw_table = nullptr;
        check(occ_acquire_table(handle_, table_name, min_version, p_next, &raw_table),
              "occ_acquire_table");
        return static_cast<const TableT*>(raw_table);
    }

    occ_device_handle raw() const noexcept { return handle_; }

private:
    occ_device_handle handle_ = nullptr;
};

class Stream {
public:
    explicit Stream(const Device& dev) {
        check(occ_stream_create(dev.raw(), &handle_), "occ_stream_create");
    }
    ~Stream() {
        if (handle_) occ_stream_destroy(handle_);
    }

    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    Stream(Stream&& o) noexcept : handle_(std::exchange(o.handle_, nullptr)) {}
    Stream& operator=(Stream&& o) noexcept {
        if (this != &o) {
            if (handle_) occ_stream_destroy(handle_);
            handle_ = std::exchange(o.handle_, nullptr);
        }
        return *this;
    }

    void sync() const { check(occ_stream_synchronize(handle_), "occ_stream_synchronize"); }
    occ_stream_handle raw() const noexcept { return handle_; }

private:
    occ_stream_handle handle_ = nullptr;
};

template <typename T>
class Buffer {
public:
    Buffer(const Device& dev, size_t count)
        : dev_(dev.raw()), count_(count) {
        check(occ_malloc(dev_, count * sizeof(T), &ptr_), "occ_malloc");
    }
    ~Buffer() {
        if (ptr_) (void)occ_free(dev_, ptr_);
    }

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    Buffer(Buffer&& o) noexcept
        : dev_(std::exchange(o.dev_, nullptr)),
          ptr_(std::exchange(o.ptr_, nullptr)),
          count_(std::exchange(o.count_, 0)) {}

    void copy_from_host(const Stream& stream, const T* src, size_t count) {
        check(occ_memcpy_h2d_async(stream.raw(), ptr_, src, count * sizeof(T)),
              "occ_memcpy_h2d_async");
    }

    void copy_from_host(const Stream& stream, const std::vector<T>& src) {
        copy_from_host(stream, src.data(), src.size());
    }

    void copy_to_host(const Stream& stream, T* dst, size_t count) const {
        check(occ_memcpy_d2h_async(stream.raw(), dst, ptr_, count * sizeof(T)),
              "occ_memcpy_d2h_async");
    }

    void copy_to_host(const Stream& stream, std::vector<T>& dst) const {
        copy_to_host(stream, dst.data(), dst.size());
    }

    void* raw() noexcept { return ptr_; }
    const void* raw() const noexcept { return ptr_; }
    void** raw_addr() noexcept { return &ptr_; }
    size_t size() const noexcept { return count_; }
    size_t bytes() const noexcept { return count_ * sizeof(T); }

private:
    occ_device_handle dev_ = nullptr;
    void* ptr_ = nullptr;
    size_t count_ = 0;
};

class Kernel {
public:
    explicit Kernel(occ_kernel_handle h) noexcept : handle_(h) {}
    ~Kernel() {
        if (handle_) occ_kernel_destroy(handle_);
    }

    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    Kernel(Kernel&& o) noexcept : handle_(std::exchange(o.handle_, nullptr)) {}
    Kernel& operator=(Kernel&& o) noexcept {
        if (this != &o) {
            if (handle_) occ_kernel_destroy(handle_);
            handle_ = std::exchange(o.handle_, nullptr);
        }
        return *this;
    }

    void launch(const Stream& stream, occ_launch_config_t cfg,
                void** args, size_t arg_count) const {
        check(occ_launch_kernel(stream.raw(), handle_, cfg, args, arg_count),
              "occ_launch_kernel");
    }

    occ_kernel_handle raw() const noexcept { return handle_; }

private:
    occ_kernel_handle handle_ = nullptr;
};

class Module {
public:
    Module(const Device& dev, const occ_payload_desc_t& payload) {
        check(occ_module_load_payload(dev.raw(), &payload, &handle_),
              "occ_module_load_payload");
    }

    Module(const Device& dev, const std::vector<occ_payload_desc_t>& bundle,
           size_t* out_selected_index = nullptr) {
        check(occ_module_load_bundle(dev.raw(), bundle.data(), bundle.size(),
                                     &handle_, out_selected_index),
              "occ_module_load_bundle");
    }

    ~Module() {
        if (handle_) occ_module_destroy(handle_);
    }

    Module(const Module&) = delete;
    Module& operator=(const Module&) = delete;

    Module(Module&& o) noexcept : handle_(std::exchange(o.handle_, nullptr)) {}

    Kernel kernel(const char* name) const {
        occ_kernel_handle kh = nullptr;
        check(occ_kernel_get(handle_, name, &kh), "occ_kernel_get");
        return Kernel(kh);
    }

    occ_module_handle raw() const noexcept { return handle_; }

private:
    occ_module_handle handle_ = nullptr;
};

class Event {
public:
    explicit Event(const Device& dev) {
        check(occ_event_create(dev.raw(), &handle_), "occ_event_create");
    }
    ~Event() {
        if (handle_) occ_event_destroy(handle_);
    }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;

    void record(const Stream& stream) const {
        check(occ_event_record(handle_, stream.raw()), "occ_event_record");
    }
    void sync() const { check(occ_event_synchronize(handle_), "occ_event_synchronize"); }
    static double elapsed_ms(const Event& start, const Event& end) {
        double ms = 0.0;
        check(occ_event_elapsed_ms(start.handle_, end.handle_, &ms), "occ_event_elapsed_ms");
        return ms;
    }

private:
    occ_event_handle handle_ = nullptr;
};

class MemoryPool {
public:
    explicit MemoryPool(const Device& dev) {
        check(occ_pool_create(dev.raw(), &handle_), "occ_pool_create");
    }
    ~MemoryPool() {
        if (handle_) occ_pool_destroy(handle_);
    }
    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    void* alloc(size_t bytes) const {
        void* p = nullptr;
        check(occ_pool_alloc(handle_, bytes, &p), "occ_pool_alloc");
        return p;
    }
    void free(void* ptr) const {
        check(occ_pool_free(handle_, ptr), "occ_pool_free");
    }
    occ_pool_stats_t stats() const {
        occ_pool_stats_t s{};
        check(occ_pool_get_stats(handle_, &s), "occ_pool_get_stats");
        return s;
    }

private:
    occ_pool_handle handle_ = nullptr;
};

class CaptureGraph {
public:
    explicit CaptureGraph(const Device& dev) {
        check(occ_graph_begin_capture(dev.raw(), &handle_), "occ_graph_begin_capture");
    }
    ~CaptureGraph() {
        if (handle_) occ_graph_destroy(handle_);
    }
    CaptureGraph(const CaptureGraph&) = delete;
    CaptureGraph& operator=(const CaptureGraph&) = delete;

    void add_launch(const Kernel& kernel, occ_launch_config_t cfg,
                    void** args, size_t arg_count) const {
        check(occ_graph_add_launch(handle_, kernel.raw(), cfg, args, arg_count),
              "occ_graph_add_launch");
    }
    void end() const { check(occ_graph_end_capture(handle_), "occ_graph_end_capture"); }
    void launch(const Stream& stream) const {
        check(occ_graph_launch(handle_, stream.raw()), "occ_graph_launch");
    }

private:
    occ_graph_handle handle_ = nullptr;
};

} // namespace occ

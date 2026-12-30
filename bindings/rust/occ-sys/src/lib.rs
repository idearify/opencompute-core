//! Raw C ABI bindings matching `include/occ/occ.h`.

#![allow(non_camel_case_types, non_snake_case, dead_code)]

use std::ffi::{c_char, c_void};

pub const OCC_API_VERSION_1_0: u32 = 0x0001_0000;

pub type occ_status_t = i32;
pub const OCC_SUCCESS: occ_status_t = 0;
pub const OCC_ERROR_INVALID_ARG: occ_status_t = 1;
pub const OCC_ERROR_OUT_OF_MEMORY: occ_status_t = 2;
pub const OCC_ERROR_DEVICE_LOST: occ_status_t = 3;
pub const OCC_ERROR_UNSUPPORTED: occ_status_t = 4;
pub const OCC_ERROR_INCOMPATIBLE_PAYLOAD: occ_status_t = 5;

#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct occ_ext_header_t {
    pub struct_type: u32,
    pub required: u32,
    pub p_next: *const occ_ext_header_t,
}

#[repr(C)]
pub struct occ_instance_t { _private: [u8; 0] }
#[repr(C)]
pub struct occ_device_t { _private: [u8; 0] }
#[repr(C)]
pub struct occ_stream_t { _private: [u8; 0] }
#[repr(C)]
pub struct occ_module_t { _private: [u8; 0] }
#[repr(C)]
pub struct occ_kernel_t { _private: [u8; 0] }

pub type occ_instance_handle = *mut occ_instance_t;
pub type occ_device_handle = *mut occ_device_t;
pub type occ_stream_handle = *mut occ_stream_t;
pub type occ_module_handle = *mut occ_module_t;
pub type occ_kernel_handle = *mut occ_kernel_t;

#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct occ_payload_desc_t {
    pub format_tag: *const c_char,
    pub bytes: *const c_void,
    pub size: usize,
    pub p_next: *const occ_ext_header_t,
}

#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct occ_launch_config_t {
    pub grid_x: u32,
    pub grid_y: u32,
    pub grid_z: u32,
    pub block_x: u32,
    pub block_y: u32,
    pub block_z: u32,
    pub shared_mem_bytes: u32,
    pub p_next: *const occ_ext_header_t,
}

#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct occ_device_info_t {
    pub provider_id: [c_char; 128],
    pub implementation_tag: [c_char; 128],
    pub abi_version: u32,
    pub max_block_threads: u32,
    pub max_shared_mem_bytes: u32,
    pub local_device_index: u32,
}

extern "C" {
    pub fn occ_init(p_next: *const occ_ext_header_t, device_count: *mut u32) -> occ_status_t;
    pub fn occ_shutdown();
    pub fn occ_status_string(status: occ_status_t) -> *const c_char;
    pub fn occ_device_get_info(index: u32, out_info: *mut occ_device_info_t) -> occ_status_t;
    pub fn occ_query_extension(
        device_index: u32,
        ext_name: *const c_char,
        out_version: *mut u32,
    ) -> occ_status_t;
    pub fn occ_get_proc_address(symbol_name: *const c_char) -> *mut c_void;

    pub fn occ_device_create(index: u32, out_device: *mut occ_device_handle) -> occ_status_t;
    pub fn occ_device_destroy(device: occ_device_handle);

    pub fn occ_stream_create(device: occ_device_handle, out_stream: *mut occ_stream_handle) -> occ_status_t;
    pub fn occ_stream_synchronize(stream: occ_stream_handle) -> occ_status_t;
    pub fn occ_stream_destroy(stream: occ_stream_handle);

    pub fn occ_malloc(device: occ_device_handle, bytes: usize, out_ptr: *mut *mut c_void) -> occ_status_t;
    pub fn occ_free(device: occ_device_handle, ptr: *mut c_void) -> occ_status_t;
    pub fn occ_memcpy_h2d_async(
        stream: occ_stream_handle,
        dst: *mut c_void,
        src: *const c_void,
        bytes: usize,
    ) -> occ_status_t;
    pub fn occ_memcpy_d2h_async(
        stream: occ_stream_handle,
        dst: *mut c_void,
        src: *const c_void,
        bytes: usize,
    ) -> occ_status_t;

    pub fn occ_module_load_payload(
        device: occ_device_handle,
        payload: *const occ_payload_desc_t,
        out_module: *mut occ_module_handle,
    ) -> occ_status_t;
    pub fn occ_module_load_bundle(
        device: occ_device_handle,
        payloads: *const occ_payload_desc_t,
        payload_count: usize,
        out_module: *mut occ_module_handle,
        out_selected_index: *mut usize,
    ) -> occ_status_t;
    pub fn occ_module_destroy(module: occ_module_handle);

    pub fn occ_kernel_get(
        module: occ_module_handle,
        name: *const c_char,
        out_kernel: *mut occ_kernel_handle,
    ) -> occ_status_t;
    pub fn occ_kernel_destroy(kernel: occ_kernel_handle);

    pub fn occ_launch_kernel(
        stream: occ_stream_handle,
        kernel: occ_kernel_handle,
        cfg: occ_launch_config_t,
        kernel_args: *mut *mut c_void,
        arg_count: usize,
    ) -> occ_status_t;
}

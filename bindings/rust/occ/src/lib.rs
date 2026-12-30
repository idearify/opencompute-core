//! Safe, RAII-managed Rust wrapper over OpenCompute Core (`occ-sys`).

use std::ffi::{c_void, CStr, CString};
use std::fmt;
use std::marker::PhantomData;
use std::mem::size_of;
use std::ptr;

pub use occ_sys as sys;

#[derive(Debug, Copy, Clone, Eq, PartialEq)]
pub enum Status {
    InvalidArg,
    OutOfMemory,
    DeviceLost,
    Unsupported,
    IncompatiblePayload,
    Unknown(i32),
}

impl fmt::Display for Status {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Status::InvalidArg => write!(f, "OCC_ERROR_INVALID_ARG"),
            Status::OutOfMemory => write!(f, "OCC_ERROR_OUT_OF_MEMORY"),
            Status::DeviceLost => write!(f, "OCC_ERROR_DEVICE_LOST"),
            Status::Unsupported => write!(f, "OCC_ERROR_UNSUPPORTED"),
            Status::IncompatiblePayload => write!(f, "OCC_ERROR_INCOMPATIBLE_PAYLOAD"),
            Status::Unknown(code) => write!(f, "OCC_ERROR_UNKNOWN({})", code),
        }
    }
}

impl std::error::Error for Status {}

pub type Result<T> = std::result::Result<T, Status>;

fn check(code: sys::occ_status_t) -> Result<()> {
    match code {
        sys::OCC_SUCCESS => Ok(()),
        sys::OCC_ERROR_INVALID_ARG => Err(Status::InvalidArg),
        sys::OCC_ERROR_OUT_OF_MEMORY => Err(Status::OutOfMemory),
        sys::OCC_ERROR_DEVICE_LOST => Err(Status::DeviceLost),
        sys::OCC_ERROR_UNSUPPORTED => Err(Status::Unsupported),
        sys::OCC_ERROR_INCOMPATIBLE_PAYLOAD => Err(Status::IncompatiblePayload),
        other => Err(Status::Unknown(other)),
    }
}

#[derive(Debug, Clone)]
pub struct DeviceInfo {
    pub provider_id: String,
    pub implementation_tag: String,
    pub abi_version: u32,
    pub max_block_threads: u32,
    pub max_shared_mem_bytes: u32,
}

#[derive(Debug, Copy, Clone)]
pub struct LaunchConfig {
    pub grid: (u32, u32, u32),
    pub block: (u32, u32, u32),
    pub shared_mem_bytes: u32,
}

impl LaunchConfig {
    pub fn linear(total: u32, block_x: u32) -> Self {
        let bx = block_x.max(1);
        let gx = (total + bx - 1) / bx;
        Self {
            grid: (gx, 1, 1),
            block: (bx, 1, 1),
            shared_mem_bytes: 0,
        }
    }

    fn to_sys(self) -> sys::occ_launch_config_t {
        sys::occ_launch_config_t {
            grid_x: self.grid.0,
            grid_y: self.grid.1,
            grid_z: self.grid.2,
            block_x: self.block.0,
            block_y: self.block.1,
            block_z: self.block.2,
            shared_mem_bytes: self.shared_mem_bytes,
            p_next: ptr::null(),
        }
    }
}

pub struct Runtime {
    device_count: u32,
}

impl Runtime {
    pub fn init() -> Result<Self> {
        let mut count = 0u32;
        check(unsafe { sys::occ_init(ptr::null(), &mut count) })?;
        Ok(Self { device_count: count })
    }

    pub fn device_count(&self) -> u32 {
        self.device_count
    }

    pub fn device_info(&self, index: u32) -> Result<DeviceInfo> {
        let mut raw = unsafe { std::mem::zeroed::<sys::occ_device_info_t>() };
        check(unsafe { sys::occ_device_get_info(index, &mut raw) })?;
        let provider_id = unsafe { CStr::from_ptr(raw.provider_id.as_ptr()) }
            .to_string_lossy()
            .into_owned();
        let implementation_tag = unsafe { CStr::from_ptr(raw.implementation_tag.as_ptr()) }
            .to_string_lossy()
            .into_owned();
        Ok(DeviceInfo {
            provider_id,
            implementation_tag,
            abi_version: raw.abi_version,
            max_block_threads: raw.max_block_threads,
            max_shared_mem_bytes: raw.max_shared_mem_bytes,
        })
    }

    pub fn create_device(&self, index: u32) -> Result<Device> {
        let mut handle: sys::occ_device_handle = ptr::null_mut();
        check(unsafe { sys::occ_device_create(index, &mut handle) })?;
        Ok(Device { handle })
    }
}

impl Drop for Runtime {
    fn drop(&mut self) {
        unsafe { sys::occ_shutdown() };
    }
}

pub struct Device {
    handle: sys::occ_device_handle,
}

unsafe impl Send for Device {}
unsafe impl Sync for Device {}

impl Device {
    pub fn create_stream(&self) -> Result<Stream> {
        let mut handle: sys::occ_stream_handle = ptr::null_mut();
        check(unsafe { sys::occ_stream_create(self.handle, &mut handle) })?;
        Ok(Stream { handle })
    }

    pub fn alloc<T: Copy>(&self, len: usize) -> Result<Buffer<T>> {
        let mut ptr: *mut c_void = ptr::null_mut();
        check(unsafe { sys::occ_malloc(self.handle, len * size_of::<T>(), &mut ptr) })?;
        Ok(Buffer {
            dev: self.handle,
            ptr,
            len,
            _marker: PhantomData,
        })
    }

    pub fn load_module(&self, format_tag: &str, bytes: &[u8]) -> Result<Module> {
        let tag = CString::new(format_tag).map_err(|_| Status::InvalidArg)?;
        let desc = sys::occ_payload_desc_t {
            format_tag: tag.as_ptr(),
            bytes: bytes.as_ptr() as *const c_void,
            size: bytes.len(),
            p_next: ptr::null(),
        };
        let mut handle: sys::occ_module_handle = ptr::null_mut();
        check(unsafe { sys::occ_module_load_payload(self.handle, &desc, &mut handle) })?;
        Ok(Module { handle })
    }
}

impl Drop for Device {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            unsafe { sys::occ_device_destroy(self.handle) };
        }
    }
}

pub struct Stream {
    handle: sys::occ_stream_handle,
}

unsafe impl Send for Stream {}

impl Stream {
    pub fn synchronize(&self) -> Result<()> {
        check(unsafe { sys::occ_stream_synchronize(self.handle) })
    }
}

impl Drop for Stream {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            unsafe { sys::occ_stream_destroy(self.handle) };
        }
    }
}

pub struct Buffer<T: Copy> {
    dev: sys::occ_device_handle,
    ptr: *mut c_void,
    len: usize,
    _marker: PhantomData<T>,
}

unsafe impl<T: Copy + Send> Send for Buffer<T> {}

impl<T: Copy> Buffer<T> {
    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    pub fn as_arg_ptr(&mut self) -> *mut c_void {
        (&mut self.ptr as *mut *mut c_void) as *mut c_void
    }

    pub fn copy_from_slice(&mut self, stream: &Stream, src: &[T]) -> Result<()> {
        if src.len() > self.len {
            return Err(Status::InvalidArg);
        }
        check(unsafe {
            sys::occ_memcpy_h2d_async(
                stream.handle,
                self.ptr,
                src.as_ptr() as *const c_void,
                src.len() * size_of::<T>(),
            )
        })
    }

    pub fn copy_to_slice(&self, stream: &Stream, dst: &mut [T]) -> Result<()> {
        if dst.len() > self.len {
            return Err(Status::InvalidArg);
        }
        check(unsafe {
            sys::occ_memcpy_d2h_async(
                stream.handle,
                dst.as_mut_ptr() as *mut c_void,
                self.ptr,
                dst.len() * size_of::<T>(),
            )
        })
    }
}

impl<T: Copy> Drop for Buffer<T> {
    fn drop(&mut self) {
        if !self.ptr.is_null() {
            let _ = unsafe { sys::occ_free(self.dev, self.ptr) };
        }
    }
}

pub struct Module {
    handle: sys::occ_module_handle,
}

impl Module {
    pub fn kernel(&self, name: &str) -> Result<Kernel> {
        let cname = CString::new(name).map_err(|_| Status::InvalidArg)?;
        let mut handle: sys::occ_kernel_handle = ptr::null_mut();
        check(unsafe { sys::occ_kernel_get(self.handle, cname.as_ptr(), &mut handle) })?;
        Ok(Kernel { handle })
    }
}

impl Drop for Module {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            unsafe { sys::occ_module_destroy(self.handle) };
        }
    }
}

pub struct Kernel {
    handle: sys::occ_kernel_handle,
}

impl Kernel {
    /// Launches the kernel with raw parameter pointers matching the IR signature.
    ///
    /// # Safety
    /// Caller must ensure every pointer in `args` remains valid for the duration of the launch.
    pub unsafe fn launch(
        &self,
        stream: &Stream,
        cfg: LaunchConfig,
        args: &mut [*mut c_void],
    ) -> Result<()> {
        check(sys::occ_launch_kernel(
            stream.handle,
            self.handle,
            cfg.to_sys(),
            args.as_mut_ptr(),
            args.len(),
        ))
    }
}

impl Drop for Kernel {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            unsafe { sys::occ_kernel_destroy(self.handle) };
        }
    }
}

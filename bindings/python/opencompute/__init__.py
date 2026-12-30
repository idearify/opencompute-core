"""OpenCompute Core (OCC) Python bindings with zero-copy DLPack interop."""

from .runtime import (
    Buffer,
    Device,
    DeviceInfo,
    Kernel,
    LaunchConfig,
    Module,
    OCCError,
    OCCStatus,
    PayloadDesc,
    Runtime,
    Stream,
)
from .dlpack import (
    DLDeviceType,
    DLDataTypeCode,
    DLDataType,
    DLDevice,
    DLTensor,
    DLManagedTensor,
    from_dlpack,
)
from .adapters import (
    BackendRunResult,
    fma,
    run_across_all_backends,
    saxpy,
    vec_add,
)

__all__ = [
    "Buffer",
    "Device",
    "DeviceInfo",
    "Kernel",
    "LaunchConfig",
    "Module",
    "OCCError",
    "OCCStatus",
    "PayloadDesc",
    "Runtime",
    "Stream",
    "DLDeviceType",
    "DLDataTypeCode",
    "DLDataType",
    "DLDevice",
    "DLTensor",
    "DLManagedTensor",
    "from_dlpack",
    "BackendRunResult",
    "vec_add",
    "saxpy",
    "fma",
    "run_across_all_backends",
]

__version__ = "1.0.0"

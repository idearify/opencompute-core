"""Minimal zero-dependency DLPack (v0.8/v1.0) structures and PyCapsule bridge."""

from __future__ import annotations

import ctypes
from enum import IntEnum
from typing import Any, Callable, Optional, Tuple


class DLDeviceType(IntEnum):
    kDLCPU = 1
    kDLCUDA = 2
    kDLCUDAHost = 3
    kDLOpenCL = 4
    kDLVulkan = 7
    kDLMetal = 8
    kDLROCM = 10
    kDLExtDev = 12


class DLDataTypeCode(IntEnum):
    kDLInt = 0
    kDLUInt = 1
    kDLFloat = 2
    kDLOpaqueHandle = 3
    kDLBfloat = 4
    kDLComplex = 5


class DLDevice(ctypes.Structure):
    _fields_ = [
        ("device_type", ctypes.c_int32),
        ("device_id", ctypes.c_int32),
    ]


class DLDataType(ctypes.Structure):
    _fields_ = [
        ("code", ctypes.c_uint8),
        ("bits", ctypes.c_uint8),
        ("lanes", ctypes.c_uint16),
    ]


class DLTensor(ctypes.Structure):
    _fields_ = [
        ("data", ctypes.c_void_p),
        ("device", DLDevice),
        ("ndim", ctypes.c_int32),
        ("dtype", DLDataType),
        ("shape", ctypes.POINTER(ctypes.c_int64)),
        ("strides", ctypes.POINTER(ctypes.c_int64)),
        ("byte_offset", ctypes.c_uint64),
    ]


class DLManagedTensor(ctypes.Structure):
    pass


_DELETER_FUNC = ctypes.CFUNCTYPE(None, ctypes.POINTER(DLManagedTensor))

DLManagedTensor._fields_ = [
    ("dl_tensor", DLTensor),
    ("manager_ctx", ctypes.c_void_p),
    ("deleter", _DELETER_FUNC),
]

# CPython PyCapsule helpers
_PyCapsule_New = ctypes.pythonapi.PyCapsule_New
_PyCapsule_New.restype = ctypes.py_object
_PyCapsule_New.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_void_p]

_PyCapsule_GetPointer = ctypes.pythonapi.PyCapsule_GetPointer
_PyCapsule_GetPointer.restype = ctypes.c_void_p
_PyCapsule_GetPointer.argtypes = [ctypes.py_object, ctypes.c_char_p]

_PyCapsule_SetName = ctypes.pythonapi.PyCapsule_SetName
_PyCapsule_SetName.restype = ctypes.c_int
_PyCapsule_SetName.argtypes = [ctypes.py_object, ctypes.c_char_p]

_PyCapsule_IsValid = ctypes.pythonapi.PyCapsule_IsValid
_PyCapsule_IsValid.restype = ctypes.c_int
_PyCapsule_IsValid.argtypes = [ctypes.c_void_p, ctypes.c_char_p]

_CAPSULE_DESTRUCTOR = ctypes.CFUNCTYPE(None, ctypes.c_void_p)

# Keep live Python references alive until the consumer invokes the DLPack deleter.
_LIVE_MANAGED: dict[int, tuple[Any, ...]] = {}


def make_dlpack_capsule(
    data_ptr: int,
    shape: Tuple[int, ...],
    dtype_code: int = DLDataTypeCode.kDLFloat,
    bits: int = 32,
    device_type: int = DLDeviceType.kDLCPU,
    device_id: int = 0,
    owner: Any = None,
) -> Any:
    """Create a DLPack-compliant PyCapsule named 'dltensor'."""
    ndim = len(shape)
    shape_arr = (ctypes.c_int64 * ndim)(*shape)
    strides_list = [1] * ndim
    for i in range(ndim - 2, -1, -1):
        strides_list[i] = strides_list[i + 1] * shape[i + 1]
    strides_arr = (ctypes.c_int64 * ndim)(*strides_list)

    managed = DLManagedTensor()
    managed.dl_tensor.data = ctypes.c_void_p(data_ptr)
    managed.dl_tensor.device = DLDevice(device_type, device_id)
    managed.dl_tensor.ndim = ndim
    managed.dl_tensor.dtype = DLDataType(dtype_code, bits, 1)
    managed.dl_tensor.shape = ctypes.cast(shape_arr, ctypes.POINTER(ctypes.c_int64))
    managed.dl_tensor.strides = ctypes.cast(strides_arr, ctypes.POINTER(ctypes.c_int64))
    managed.dl_tensor.byte_offset = 0
    managed.manager_ctx = None

    key = ctypes.addressof(managed)

    def _deleter(_ptr: Any) -> None:
        _LIVE_MANAGED.pop(key, None)

    deleter_cb = _DELETER_FUNC(_deleter)
    managed.deleter = deleter_cb

    def _capsule_destructor(cap_ptr: Any) -> None:
        # Use raw c_void_p so ctypes never alters the dying capsule's refcount.
        if _PyCapsule_IsValid(cap_ptr, b"dltensor"):
            _LIVE_MANAGED.pop(key, None)

    cap_dtor = _CAPSULE_DESTRUCTOR(_capsule_destructor)
    _LIVE_MANAGED[key] = (managed, shape_arr, strides_arr, deleter_cb, cap_dtor, owner)

    cap = _PyCapsule_New(
        ctypes.c_void_p(key),
        b"dltensor",
        ctypes.cast(cap_dtor, ctypes.c_void_p),
    )
    return cap


def from_dlpack(obj: Any) -> dict[str, Any]:
    """Consume any object implementing `__dlpack__` and return tensor view metadata."""
    cap = obj.__dlpack__() if hasattr(obj, "__dlpack__") else obj
    if not _PyCapsule_IsValid(ctypes.c_void_p(id(cap)), b"dltensor"):
        raise ValueError("Expected a valid DLPack 'dltensor' PyCapsule.")

    raw_ptr = _PyCapsule_GetPointer(cap, b"dltensor")
    managed = DLManagedTensor.from_address(raw_ptr)
    t = managed.dl_tensor
    shape = tuple(t.shape[i] for i in range(t.ndim))
    strides = (
        tuple(t.strides[i] for i in range(t.ndim)) if bool(t.strides) else None
    )
    _PyCapsule_SetName(cap, b"used_dltensor")

    def _release() -> None:
        if bool(managed.deleter):
            managed.deleter(ctypes.pointer(managed))

    return {
        "data_ptr": int(t.data or 0) + int(t.byte_offset),
        "shape": shape,
        "strides": strides,
        "dtype_code": int(t.dtype.code),
        "bits": int(t.dtype.bits),
        "lanes": int(t.dtype.lanes),
        "device_type": int(t.device.device_type),
        "device_id": int(t.device.device_id),
        "release": _release,
    }

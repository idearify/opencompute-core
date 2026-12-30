"""High-level Pythonic API for OpenCompute Core (OCC)."""

from __future__ import annotations

import ctypes
from dataclasses import dataclass
from enum import IntEnum
from pathlib import Path
from typing import Any, Optional, Sequence, Tuple

from ._ffi import (
    OCCDeviceInfo,
    OCCLaunchConfig,
    OCCPayloadDesc,
    load_occ_library,
)
from .dlpack import DLDataTypeCode, DLDeviceType, make_dlpack_capsule


class OCCStatus(IntEnum):
    SUCCESS = 0
    INVALID_ARG = 1
    OUT_OF_MEMORY = 2
    DEVICE_LOST = 3
    UNSUPPORTED = 4
    INCOMPATIBLE_PAYLOAD = 5


class OCCError(RuntimeError):
    def __init__(self, status: int, context: str = "") -> None:
        self.status = OCCStatus(status) if status in OCCStatus._value2member_map_ else status
        msg = f"OCC error {self.status!r} ({status})"
        if context:
            msg = f"{msg} in {context}"
        super().__init__(msg)


def _check(status: int, context: str = "") -> None:
    if status != OCCStatus.SUCCESS:
        raise OCCError(status, context)


@dataclass(frozen=True)
class DeviceInfo:
    provider_id: str
    implementation_tag: str
    abi_version: int
    max_block_threads: int
    max_shared_mem_bytes: int
    local_device_index: int


@dataclass(frozen=True)
class PayloadDesc:
    format_tag: str
    data: bytes


@dataclass(frozen=True)
class LaunchConfig:
    grid: Tuple[int, int, int] = (1, 1, 1)
    block: Tuple[int, int, int] = (1, 1, 1)
    shared_mem_bytes: int = 0

    def to_c(self) -> OCCLaunchConfig:
        return OCCLaunchConfig(
            grid_x=self.grid[0],
            grid_y=self.grid[1],
            grid_z=self.grid[2],
            block_x=self.block[0],
            block_y=self.block[1],
            block_z=self.block[2],
            shared_mem_bytes=self.shared_mem_bytes,
            p_next=None,
        )


class Runtime:
    def __init__(self, lib_path: Optional[str | Path] = None) -> None:
        self._lib = load_occ_library(lib_path)
        count = ctypes.c_uint32(0)
        _check(self._lib.occ_init(None, ctypes.byref(count)), "occ_init")
        self._device_count = int(count.value)
        self._closed = False

    @property
    def device_count(self) -> int:
        return self._device_count

    def device_info(self, index: int = 0) -> DeviceInfo:
        info = OCCDeviceInfo()
        _check(self._lib.occ_device_get_info(index, ctypes.byref(info)), "occ_device_get_info")
        return DeviceInfo(
            provider_id=info.provider_id.decode("utf-8", errors="replace"),
            implementation_tag=info.implementation_tag.decode("utf-8", errors="replace"),
            abi_version=int(info.abi_version),
            max_block_threads=int(info.max_block_threads),
            max_shared_mem_bytes=int(info.max_shared_mem_bytes),
            local_device_index=int(info.local_device_index),
        )

    def query_extension(self, device_index: int, ext_name: str) -> int:
        ver = ctypes.c_uint32(0)
        st = self._lib.occ_query_extension(device_index, ext_name.encode("utf-8"), ctypes.byref(ver))
        if st == OCCStatus.UNSUPPORTED:
            return 0
        _check(st, "occ_query_extension")
        return int(ver.value)

    def create_device(self, index: int = 0) -> "Device":
        return Device(self._lib, index)

    def close(self) -> None:
        if not self._closed:
            self._lib.occ_shutdown()
            self._closed = True

    def __enter__(self) -> "Runtime":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if not getattr(self, "_closed", True):
            self.close()


class Device:
    def __init__(self, lib: ctypes.CDLL, index: int = 0) -> None:
        self._lib = lib
        self._handle = ctypes.c_void_p(0)
        _check(self._lib.occ_device_create(index, ctypes.byref(self._handle)), "occ_device_create")

    def create_stream(self) -> "Stream":
        return Stream(self._lib, self._handle)

    def alloc(self, shape: Tuple[int, ...] | int, itemsize: int = 4) -> "Buffer":
        if isinstance(shape, int):
            shape = (shape,)
        return Buffer(self._lib, self._handle, shape, itemsize=itemsize)

    def load_module(self, format_tag: str, data: bytes | str) -> "Module":
        raw = data.encode("utf-8") if isinstance(data, str) else data
        buf = ctypes.create_string_buffer(raw, len(raw))
        desc = OCCPayloadDesc(
            format_tag=format_tag.encode("utf-8"),
            bytes=ctypes.cast(buf, ctypes.c_void_p),
            size=len(raw),
            p_next=None,
        )
        mod = ctypes.c_void_p(0)
        _check(
            self._lib.occ_module_load_payload(self._handle, ctypes.byref(desc), ctypes.byref(mod)),
            "occ_module_load_payload",
        )
        return Module(self._lib, mod, selected_index=0)

    def load_bundle(self, payloads: Sequence[PayloadDesc]) -> "Module":
        arr_t = OCCPayloadDesc * len(payloads)
        arr = arr_t()
        keepalive = []
        for i, p in enumerate(payloads):
            b = ctypes.create_string_buffer(p.data, len(p.data))
            tag = p.format_tag.encode("utf-8")
            keepalive.append((b, tag))
            arr[i].format_tag = tag
            arr[i].bytes = ctypes.cast(b, ctypes.c_void_p)
            arr[i].size = len(p.data)
            arr[i].p_next = None

        mod = ctypes.c_void_p(0)
        chosen = ctypes.c_size_t(0)
        _check(
            self._lib.occ_module_load_bundle(
                self._handle, arr, len(payloads), ctypes.byref(mod), ctypes.byref(chosen)
            ),
            "occ_module_load_bundle",
        )
        return Module(self._lib, mod, selected_index=int(chosen.value))

    def close(self) -> None:
        if self._handle and self._handle.value:
            self._lib.occ_device_destroy(self._handle)
            self._handle = ctypes.c_void_p(0)

    def __enter__(self) -> "Device":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if hasattr(self, "_handle"):
            self.close()


class Stream:
    def __init__(self, lib: ctypes.CDLL, dev_handle: ctypes.c_void_p) -> None:
        self._lib = lib
        self._handle = ctypes.c_void_p(0)
        _check(self._lib.occ_stream_create(dev_handle, ctypes.byref(self._handle)), "occ_stream_create")

    def sync(self) -> None:
        _check(self._lib.occ_stream_synchronize(self._handle), "occ_stream_synchronize")

    def close(self) -> None:
        if self._handle and self._handle.value:
            self._lib.occ_stream_destroy(self._handle)
            self._handle = ctypes.c_void_p(0)

    def __enter__(self) -> "Stream":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if hasattr(self, "_handle"):
            self.close()


class Buffer:
    """Device memory buffer with DLPack zero-copy protocol (`__dlpack__`)."""

    def __init__(
        self,
        lib: ctypes.CDLL,
        dev_handle: ctypes.c_void_p,
        shape: Tuple[int, ...],
        itemsize: int = 4,
    ) -> None:
        self._lib = lib
        self._dev = dev_handle
        self.shape = tuple(int(d) for d in shape)
        self.itemsize = int(itemsize)
        numel = 1
        for d in self.shape:
            numel *= d
        self.nbytes = numel * self.itemsize
        self._ptr = ctypes.c_void_p(0)
        _check(self._lib.occ_malloc(self._dev, self.nbytes, ctypes.byref(self._ptr)), "occ_malloc")

    @property
    def ptr(self) -> ctypes.c_void_p:
        return self._ptr

    def copy_from_bytes(self, stream: Stream, data: bytes | memoryview | Any) -> None:
        if hasattr(data, "tobytes"):
            raw = data.tobytes()
        else:
            raw = bytes(data)
        if len(raw) > self.nbytes:
            raise ValueError(f"Source size {len(raw)} exceeds buffer size {self.nbytes}")
        c_buf = ctypes.create_string_buffer(raw, len(raw))
        _check(
            self._lib.occ_memcpy_h2d_async(stream._handle, self._ptr, c_buf, len(raw)),
            "occ_memcpy_h2d_async",
        )

    def copy_to_bytes(self, stream: Stream) -> bytes:
        c_buf = ctypes.create_string_buffer(self.nbytes)
        _check(
            self._lib.occ_memcpy_d2h_async(stream._handle, c_buf, self._ptr, self.nbytes),
            "occ_memcpy_d2h_async",
        )
        stream.sync()
        return c_buf.raw

    def __dlpack_device__(self) -> Tuple[int, int]:
        return (int(DLDeviceType.kDLCPU), 0)

    def __dlpack__(self, stream: Any = None) -> Any:  # noqa: ARG002
        if not self._ptr or not self._ptr.value:
            raise RuntimeError("Cannot export closed Buffer via DLPack.")
        return make_dlpack_capsule(
            data_ptr=int(self._ptr.value),
            shape=self.shape,
            dtype_code=DLDataTypeCode.kDLFloat,
            bits=self.itemsize * 8,
            device_type=DLDeviceType.kDLCPU,
            device_id=0,
            owner=self,
        )

    def close(self) -> None:
        if self._ptr and self._ptr.value:
            self._lib.occ_free(self._dev, self._ptr)
            self._ptr = ctypes.c_void_p(0)

    def __enter__(self) -> "Buffer":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if hasattr(self, "_ptr"):
            self.close()


class Module:
    def __init__(self, lib: ctypes.CDLL, handle: ctypes.c_void_p, selected_index: int = 0) -> None:
        self._lib = lib
        self._handle = handle
        self.selected_index = selected_index

    def kernel(self, name: str) -> "Kernel":
        kh = ctypes.c_void_p(0)
        _check(self._lib.occ_kernel_get(self._handle, name.encode("utf-8"), ctypes.byref(kh)), "occ_kernel_get")
        return Kernel(self._lib, kh)

    def close(self) -> None:
        if self._handle and self._handle.value:
            self._lib.occ_module_destroy(self._handle)
            self._handle = ctypes.c_void_p(0)

    def __enter__(self) -> "Module":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if hasattr(self, "_handle"):
            self.close()


class Kernel:
    def __init__(self, lib: ctypes.CDLL, handle: ctypes.c_void_p) -> None:
        self._lib = lib
        self._handle = handle

    def launch(self, stream: Stream, cfg: LaunchConfig, args: Sequence[Any]) -> None:
        c_args = (ctypes.c_void_p * len(args))()
        keepalive = []
        for i, arg in enumerate(args):
            if isinstance(arg, Buffer):
                slot = ctypes.c_void_p(arg.ptr.value)
                keepalive.append(slot)
                c_args[i] = ctypes.cast(ctypes.byref(slot), ctypes.c_void_p)
            elif isinstance(arg, int):
                slot = ctypes.c_uint32(arg)
                keepalive.append(slot)
                c_args[i] = ctypes.cast(ctypes.byref(slot), ctypes.c_void_p)
            elif isinstance(arg, float):
                slot = ctypes.c_float(arg)
                keepalive.append(slot)
                c_args[i] = ctypes.cast(ctypes.byref(slot), ctypes.c_void_p)
            else:
                raise TypeError(f"Unsupported kernel argument type: {type(arg)!r}")

        _check(
            self._lib.occ_launch_kernel(
                stream._handle, self._handle, cfg.to_c(), c_args, len(args)
            ),
            "occ_launch_kernel",
        )

    def close(self) -> None:
        if self._handle and self._handle.value:
            self._lib.occ_kernel_destroy(self._handle)
            self._handle = ctypes.c_void_p(0)

    def __enter__(self) -> "Kernel":
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def __del__(self) -> None:
        if hasattr(self, "_handle"):
            self.close()

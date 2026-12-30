"""Low-level ctypes bridge to the OpenCompute Core (OCC) C ABI (`occ.h`)."""

from __future__ import annotations

import ctypes
import os
import sys
from pathlib import Path
from typing import Optional


class OCCExtHeader(ctypes.Structure):
    pass


OCCExtHeader._fields_ = [
    ("struct_type", ctypes.c_uint32),
    ("required", ctypes.c_uint32),
    ("p_next", ctypes.POINTER(OCCExtHeader)),
]


class OCCPayloadDesc(ctypes.Structure):
    _fields_ = [
        ("format_tag", ctypes.c_char_p),
        ("bytes", ctypes.c_void_p),
        ("size", ctypes.c_size_t),
        ("p_next", ctypes.POINTER(OCCExtHeader)),
    ]


class OCCLaunchConfig(ctypes.Structure):
    _fields_ = [
        ("grid_x", ctypes.c_uint32),
        ("grid_y", ctypes.c_uint32),
        ("grid_z", ctypes.c_uint32),
        ("block_x", ctypes.c_uint32),
        ("block_y", ctypes.c_uint32),
        ("block_z", ctypes.c_uint32),
        ("shared_mem_bytes", ctypes.c_uint32),
        ("p_next", ctypes.POINTER(OCCExtHeader)),
    ]


class OCCDeviceInfo(ctypes.Structure):
    _fields_ = [
        ("provider_id", ctypes.c_char * 128),
        ("implementation_tag", ctypes.c_char * 128),
        ("abi_version", ctypes.c_uint32),
        ("max_block_threads", ctypes.c_uint32),
        ("max_shared_mem_bytes", ctypes.c_uint32),
        ("local_device_index", ctypes.c_uint32),
    ]


_LIB_CACHE: Optional[ctypes.CDLL] = None
_DLL_DIR_HANDLES = []


def _candidate_lib_paths() -> list[Path]:
    env = os.environ.get("OCC_LIB_PATH")
    candidates: list[Path] = []
    if env:
        candidates.append(Path(env))

    if sys.platform == "win32":
        names = ["occ.dll"]
    elif sys.platform == "darwin":
        names = ["libocc.dylib"]
    else:
        names = ["libocc.so"]

    repo_root = Path(__file__).resolve().parents[3]
    for name in names:
        candidates.extend([
            repo_root / "build" / "bin" / "Release" / name,
            repo_root / "build" / "bin" / "Debug" / name,
            repo_root / "build" / "bin" / name,
            Path.cwd() / "build" / "bin" / "Release" / name,
            Path.cwd() / "build" / "bin" / name,
        ])
    return candidates


def load_occ_library(lib_path: Optional[str | Path] = None) -> ctypes.CDLL:
    global _LIB_CACHE
    if _LIB_CACHE is not None and lib_path is None:
        return _LIB_CACHE

    resolved: Optional[Path] = None
    if lib_path is not None:
        resolved = Path(lib_path)
    else:
        for cand in _candidate_lib_paths():
            if cand.exists():
                resolved = cand
                break

    if resolved is None:
        raise FileNotFoundError(
            "Could not locate OpenCompute Core shared library (occ.dll / libocc.so / libocc.dylib). "
            "Build the project with CMake or set OCC_LIB_PATH."
        )

    if sys.platform == "win32" and hasattr(os, "add_dll_directory"):
        _DLL_DIR_HANDLES.append(os.add_dll_directory(str(resolved.resolve().parent)))

    lib = ctypes.CDLL(str(resolved.resolve()))
    _bind_signatures(lib)
    if lib_path is None:
        _LIB_CACHE = lib
    return lib


def _bind_signatures(lib: ctypes.CDLL) -> None:
    c_void_p = ctypes.c_void_p
    c_u32 = ctypes.c_uint32
    c_size_t = ctypes.c_size_t
    c_int = ctypes.c_int

    lib.occ_init.argtypes = [ctypes.POINTER(OCCExtHeader), ctypes.POINTER(c_u32)]
    lib.occ_init.restype = c_int

    lib.occ_shutdown.argtypes = []
    lib.occ_shutdown.restype = None

    lib.occ_status_string.argtypes = [c_int]
    lib.occ_status_string.restype = ctypes.c_char_p

    lib.occ_device_get_info.argtypes = [c_u32, ctypes.POINTER(OCCDeviceInfo)]
    lib.occ_device_get_info.restype = c_int

    lib.occ_query_extension.argtypes = [c_u32, ctypes.c_char_p, ctypes.POINTER(c_u32)]
    lib.occ_query_extension.restype = c_int

    lib.occ_get_proc_address.argtypes = [ctypes.c_char_p]
    lib.occ_get_proc_address.restype = c_void_p

    lib.occ_device_create.argtypes = [c_u32, ctypes.POINTER(c_void_p)]
    lib.occ_device_create.restype = c_int

    lib.occ_device_destroy.argtypes = [c_void_p]
    lib.occ_device_destroy.restype = None

    lib.occ_stream_create.argtypes = [c_void_p, ctypes.POINTER(c_void_p)]
    lib.occ_stream_create.restype = c_int

    lib.occ_stream_synchronize.argtypes = [c_void_p]
    lib.occ_stream_synchronize.restype = c_int

    lib.occ_stream_destroy.argtypes = [c_void_p]
    lib.occ_stream_destroy.restype = None

    lib.occ_malloc.argtypes = [c_void_p, c_size_t, ctypes.POINTER(c_void_p)]
    lib.occ_malloc.restype = c_int

    lib.occ_free.argtypes = [c_void_p, c_void_p]
    lib.occ_free.restype = c_int

    lib.occ_memcpy_h2d_async.argtypes = [c_void_p, c_void_p, c_void_p, c_size_t]
    lib.occ_memcpy_h2d_async.restype = c_int

    lib.occ_memcpy_d2h_async.argtypes = [c_void_p, c_void_p, c_void_p, c_size_t]
    lib.occ_memcpy_d2h_async.restype = c_int

    lib.occ_module_load_payload.argtypes = [
        c_void_p,
        ctypes.POINTER(OCCPayloadDesc),
        ctypes.POINTER(c_void_p),
    ]
    lib.occ_module_load_payload.restype = c_int

    lib.occ_module_load_bundle.argtypes = [
        c_void_p,
        ctypes.POINTER(OCCPayloadDesc),
        c_size_t,
        ctypes.POINTER(c_void_p),
        ctypes.POINTER(c_size_t),
    ]
    lib.occ_module_load_bundle.restype = c_int

    lib.occ_module_destroy.argtypes = [c_void_p]
    lib.occ_module_destroy.restype = None

    lib.occ_kernel_get.argtypes = [c_void_p, ctypes.c_char_p, ctypes.POINTER(c_void_p)]
    lib.occ_kernel_get.restype = c_int

    lib.occ_kernel_destroy.argtypes = [c_void_p]
    lib.occ_kernel_destroy.restype = None

    lib.occ_launch_kernel.argtypes = [
        c_void_p,
        c_void_p,
        OCCLaunchConfig,
        ctypes.POINTER(c_void_p),
        c_size_t,
    ]
    lib.occ_launch_kernel.restype = c_int

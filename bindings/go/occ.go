// Package occ provides cgo bindings to the OpenCompute Core (OCC) C ABI.
package occ

/*
#cgo CFLAGS: -I../../include
#cgo LDFLAGS: -L../../build/bin/Release -L../../build/bin -locc
#include <stdlib.h>
#include "occ/occ.h"
*/
import "C"

import (
	"fmt"
	"runtime"
	"unsafe"
)

// Status represents an OCC status code.
type Status int

const (
	Success             Status = C.OCC_SUCCESS
	ErrInvalidArg       Status = C.OCC_ERROR_INVALID_ARG
	ErrOutOfMemory      Status = C.OCC_ERROR_OUT_OF_MEMORY
	ErrDeviceLost       Status = C.OCC_ERROR_DEVICE_LOST
	ErrUnsupported      Status = C.OCC_ERROR_UNSUPPORTED
	ErrIncompatiblePayl Status = C.OCC_ERROR_INCOMPATIBLE_PAYLOAD
)

func (s Status) Error() string {
	return fmt.Sprintf("OCC error: %s (%d)", C.GoString(C.occ_status_string(C.occ_status_t(s))), int(s))
}

func toErr(st C.occ_status_t) error {
	if st == C.OCC_SUCCESS {
		return nil
	}
	return Status(st)
}

// LaunchConfig defines the 3D execution grid and block dimensions.
type LaunchConfig struct {
	GridX, GridY, GridZ uint32
	BlockX, BlockY, BlockZ uint32
	SharedMemBytes      uint32
}

// Init discovers manifest-registered plug-ins and returns the device count.
func Init() (uint32, error) {
	var count C.uint32_t
	if err := toErr(C.occ_init(nil, &count)); err != nil {
		return 0, err
	}
	return uint32(count), nil
}

// Shutdown releases all loaded plug-in providers.
func Shutdown() { C.occ_shutdown() }

// Device wraps an opaque occ_device_handle.
type Device struct {
	h C.occ_device_handle
}

// CreateDevice opens a logical device by global index.
func CreateDevice(index uint32) (*Device, error) {
	var h C.occ_device_handle
	if err := toErr(C.occ_device_create(C.uint32_t(index), &h)); err != nil {
		return nil, err
	}
	return &Device{h: h}, nil
}

// Close destroys the underlying device handle.
func (d *Device) Close() {
	if d.h != nil {
		C.occ_device_destroy(d.h)
		d.h = nil
	}
}

// Stream wraps an opaque occ_stream_handle.
type Stream struct {
	h C.occ_stream_handle
}

// CreateStream allocates an asynchronous command queue on the device.
func (d *Device) CreateStream() (*Stream, error) {
	var h C.occ_stream_handle
	if err := toErr(C.occ_stream_create(d.h, &h)); err != nil {
		return nil, err
	}
	return &Stream{h: h}, nil
}

// Synchronize waits for all queued operations on the stream to complete.
func (s *Stream) Synchronize() error {
	return toErr(C.occ_stream_synchronize(s.h))
}

// Close destroys the underlying stream handle.
func (s *Stream) Close() {
	if s.h != nil {
		C.occ_stream_destroy(s.h)
		s.h = nil
	}
}

// Buffer wraps a device memory allocation.
type Buffer struct {
	dev   C.occ_device_handle
	ptr   unsafe.Pointer
	bytes int
}

// Malloc allocates device memory.
func (d *Device) Malloc(bytes int) (*Buffer, error) {
	var p unsafe.Pointer
	if err := toErr(C.occ_malloc(d.h, C.size_t(bytes), &p)); err != nil {
		return nil, err
	}
	return &Buffer{dev: d.h, ptr: p, bytes: bytes}, nil
}

// Ptr returns the raw device pointer.
func (b *Buffer) Ptr() unsafe.Pointer {
	return b.ptr
}

// ArgPtr returns a pointer-to-pointer suitable for kernel_args slots.
func (b *Buffer) ArgPtr() unsafe.Pointer {
	return unsafe.Pointer(&b.ptr)
}

// Free releases the device buffer.
func (b *Buffer) Free() error {
	if b.ptr == nil {
		return nil
	}
	err := toErr(C.occ_free(b.dev, b.ptr))
	b.ptr = nil
	return err
}

// CopyFromFloat32 copies a host float32 slice to device memory using runtime.Pinner.
func (b *Buffer) CopyFromFloat32(stream *Stream, src []float32) error {
	if len(src) == 0 {
		return nil
	}
	var pinner runtime.Pinner
	pinner.Pin(&src[0])
	defer pinner.Unpin()
	nbytes := C.size_t(len(src) * 4)
	return toErr(C.occ_memcpy_h2d_async(stream.h, b.ptr, unsafe.Pointer(&src[0]), nbytes))
}

// CopyToFloat32 copies device memory into a host float32 slice using runtime.Pinner.
func (b *Buffer) CopyToFloat32(stream *Stream, dst []float32) error {
	if len(dst) == 0 {
		return nil
	}
	var pinner runtime.Pinner
	pinner.Pin(&dst[0])
	defer pinner.Unpin()
	nbytes := C.size_t(len(dst) * 4)
	return toErr(C.occ_memcpy_d2h_async(stream.h, unsafe.Pointer(&dst[0]), b.ptr, nbytes))
}

// Module wraps a loaded payload module.
type Module struct {
	h C.occ_module_handle
}

// LoadModule loads a tagged payload (e.g., "occ.ir.v1" or "occ.pir.v1").
func (d *Device) LoadModule(formatTag string, data []byte) (*Module, error) {
	cTag := C.CString(formatTag)
	defer C.free(unsafe.Pointer(cTag))
	var pinner runtime.Pinner
	if len(data) > 0 {
		pinner.Pin(&data[0])
		defer pinner.Unpin()
	}
	desc := C.occ_payload_desc_t{
		format_tag: cTag,
		bytes:      unsafe.Pointer(&data[0]),
		size:       C.size_t(len(data)),
		p_next:     nil,
	}
	var h C.occ_module_handle
	if err := toErr(C.occ_module_load_payload(d.h, &desc, &h)); err != nil {
		return nil, err
	}
	return &Module{h: h}, nil
}

// Close destroys the module handle.
func (m *Module) Close() {
	if m.h != nil {
		C.occ_module_destroy(m.h)
		m.h = nil
	}
}

// Kernel wraps an executable entry-point handle.
type Kernel struct {
	h C.occ_kernel_handle
}

// Kernel resolves a named kernel from the module.
func (m *Module) Kernel(name string) (*Kernel, error) {
	cName := C.CString(name)
	defer C.free(unsafe.Pointer(cName))
	var h C.occ_kernel_handle
	if err := toErr(C.occ_kernel_get(m.h, cName, &h)); err != nil {
		return nil, err
	}
	return &Kernel{h: h}, nil
}

// Close destroys the kernel handle.
func (k *Kernel) Close() {
	if k.h != nil {
		C.occ_kernel_destroy(k.h)
		k.h = nil
	}
}

// Launch submits a kernel invocation onto the stream.
func (k *Kernel) Launch(stream *Stream, cfg LaunchConfig, args []unsafe.Pointer) error {
	cCfg := C.occ_launch_config_t{
		grid_x:           C.uint32_t(cfg.GridX),
		grid_y:           C.uint32_t(cfg.GridY),
		grid_z:           C.uint32_t(cfg.GridZ),
		block_x:          C.uint32_t(cfg.BlockX),
		block_y:          C.uint32_t(cfg.BlockY),
		block_z:          C.uint32_t(cfg.BlockZ),
		shared_mem_bytes: C.uint32_t(cfg.SharedMemBytes),
		p_next:           nil,
	}
	var argPtr *unsafe.Pointer
	if len(args) > 0 {
		var pinner runtime.Pinner
		pinner.Pin(&args[0])
		defer pinner.Unpin()
		argPtr = &args[0]
	}
	return toErr(C.occ_launch_kernel(stream.h, k.h, cCfg, argPtr, C.size_t(len(args))))
}

package main

import (
	"fmt"
	"log"
	"unsafe"

	"github.com/opencompute-core/occ"
)

const vecAddIR = `OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
`

func main() {
	count, err := occ.Init()
	if err != nil {
		log.Fatal(err)
	}
	defer occ.Shutdown()
	fmt.Printf("Discovered %d OCC device(s)\n", count)

	dev, err := occ.CreateDevice(0)
	if err != nil {
		log.Fatal(err)
	}
	defer dev.Close()

	stream, err := dev.CreateStream()
	if err != nil {
		log.Fatal(err)
	}
	defer stream.Close()

	n := uint32(128)
	a := make([]float32, n)
	b := make([]float32, n)
	out := make([]float32, n)
	for i := range a {
		a[i] = float32(i)
		b[i] = float32(i * 3)
	}

	dA, _ := dev.Malloc(int(n) * 4)
	dB, _ := dev.Malloc(int(n) * 4)
	dOut, _ := dev.Malloc(int(n) * 4)
	defer dA.Free()
	defer dB.Free()
	defer dOut.Free()

	_ = dA.CopyFromFloat32(stream, a)
	_ = dB.CopyFromFloat32(stream, b)

	mod, err := dev.LoadModule("occ.ir.v1", []byte(vecAddIR))
	if err != nil {
		log.Fatal(err)
	}
	defer mod.Close()

	kernel, err := mod.Kernel("vec_add")
	if err != nil {
		log.Fatal(err)
	}
	defer kernel.Close()

	cfg := occ.LaunchConfig{GridX: 2, GridY: 1, GridZ: 1, BlockX: 64, BlockY: 1, BlockZ: 1}
	args := []unsafe.Pointer{
		dA.ArgPtr(),
		dB.ArgPtr(),
		dOut.ArgPtr(),
		unsafe.Pointer(&n),
	}
	if err := kernel.Launch(stream, cfg, args); err != nil {
		log.Fatal(err)
	}
	_ = dOut.CopyToFloat32(stream, out)
	_ = stream.Synchronize()
	fmt.Printf("Go vec_add complete (out[5]=%.1f)\n", out[5])
}

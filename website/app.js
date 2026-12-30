/* OpenCompute Core (OCC) Landing Page Interactivity */

(() => {
  "use strict";

  // -------------------------------------------------------------------------
  // 1. Mobile Navigation Toggle
  // -------------------------------------------------------------------------
  const menuToggle = document.getElementById("menuToggle");
  const navLinks = document.getElementById("navLinks");
  if (menuToggle && navLinks) {
    menuToggle.addEventListener("click", () => {
      const open = navLinks.classList.toggle("open");
      menuToggle.setAttribute("aria-expanded", String(open));
    });
    navLinks.querySelectorAll("a").forEach((a) => {
      a.addEventListener("click", () => {
        navLinks.classList.remove("open");
        menuToggle.setAttribute("aria-expanded", "false");
      });
    });
  }

  // -------------------------------------------------------------------------
  // 2. Hero Animated Compute Grid Canvas (CUDA-inspired parallel tiles)
  // -------------------------------------------------------------------------
  const canvas = document.getElementById("heroCanvas");
  if (canvas) {
    const ctx = canvas.getContext("2d");
    const tiles = [];
    let w = 0;
    let h = 0;

    const resize = () => {
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      w = canvas.clientWidth;
      h = canvas.clientHeight;
      canvas.width = Math.floor(w * dpr);
      canvas.height = Math.floor(h * dpr);
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      tiles.length = 0;
      const step = 44;
      const cols = Math.ceil(w / step) + 1;
      const rows = Math.ceil(h / step) + 1;
      for (let r = 0; r < rows; r++) {
        for (let c = 0; c < cols; c++) {
          tiles.push({
            x: c * step,
            y: r * step,
            phase: (c * 0.35 + r * 0.27) + Math.random() * 6.28,
            speed: 0.4 + Math.random() * 0.9,
            cyan: (c + r) % 7 === 0,
          });
        }
      }
    };

    resize();
    window.addEventListener("resize", resize);

    let last = 0;
    const render = (t) => {
      if (t - last > 33) {
        last = t;
        ctx.clearRect(0, 0, w, h);
        const time = t * 0.001;
        for (const tile of tiles) {
          const bias = Math.max(0, (tile.x / Math.max(w, 1) - 0.15));
          const wave = Math.sin(time * tile.speed + tile.phase) * 0.5 + 0.5;
          const alpha = (0.04 + wave * 0.22) * bias;
          if (alpha < 0.025) continue;
          ctx.strokeStyle = tile.cyan
            ? `rgba(56, 189, 248, ${alpha.toFixed(3)})`
            : `rgba(118, 224, 0, ${alpha.toFixed(3)})`;
          ctx.lineWidth = 1;
          ctx.strokeRect(tile.x + 6, tile.y + 6, 30, 30);
          if (wave > 0.86) {
            ctx.fillStyle = tile.cyan
              ? `rgba(56, 189, 248, ${(alpha * 0.55).toFixed(3)})`
              : `rgba(118, 224, 0, ${(alpha * 0.5).toFixed(3)})`;
            ctx.fillRect(tile.x + 11, tile.y + 11, 20, 20);
          }
        }
      }
      requestAnimationFrame(render);
    };
    requestAnimationFrame(render);
  }

  // -------------------------------------------------------------------------
  // 3. Copy Buttons
  // -------------------------------------------------------------------------
  document.querySelectorAll(".copy-btn").forEach((btn) => {
    btn.addEventListener("click", async () => {
      const targetId = btn.getAttribute("data-copy-target");
      const el = document.getElementById(targetId);
      if (!el) return;
      try {
        await navigator.clipboard.writeText(el.textContent || "");
        const prev = btn.textContent;
        btn.textContent = "Copied!";
        setTimeout(() => { btn.textContent = prev; }, 1400);
      } catch {
        btn.textContent = "Select & Ctrl+C";
        setTimeout(() => { btn.textContent = "Copy"; }, 1600);
      }
    });
  });

  // -------------------------------------------------------------------------
  // 4. Interactive SDK / Toolkit Quickstart Matrix
  // -------------------------------------------------------------------------
  const matrixState = { lang: "c", os: "windows", backend: "ref_cpu" };

  const CODE_SAMPLES = {
    c: {
      title: "vec_add.c",
      code: `#include "occ/occ.h"
#include <string.h>

static const char* kIr =
  "OCC_IR_V1\\nKERNEL vec_add(a, b, out, n)\\n"
  "  LET gid = GLOBAL_ID_X\\n  IF_GE gid n RET\\n"
  "  LOAD r0 a gid\\n  LOAD r1 b gid\\n"
  "  ADD r2 r0 r1\\n  STORE out gid r2\\nEND\\n";

int main(void) {
  uint32_t count = 0, n = 256;
  occ_init(NULL, &count);
  occ_device_handle dev; occ_device_create(0, &dev);
  occ_stream_handle s;   occ_stream_create(dev, &s);

  void *da, *db, *dout;
  occ_malloc(dev, n * sizeof(float), &da);
  occ_malloc(dev, n * sizeof(float), &db);
  occ_malloc(dev, n * sizeof(float), &dout);

  occ_payload_desc_t p = { "{{TAG}}", kIr, strlen(kIr), NULL };
  occ_module_handle mod; occ_module_load_payload(dev, &p, &mod);
  occ_kernel_handle k;   occ_kernel_get(mod, "vec_add", &k);

  occ_launch_config_t cfg = { 4,1,1, 64,1,1, 0, NULL };
  void* args[] = { &da, &db, &dout, &n };
  occ_launch_kernel(s, k, cfg, args, 4);
  occ_stream_synchronize(s);

  occ_shutdown();
  return 0;
}`,
    },
    cpp: {
      title: "vec_add.cpp (C++20 RAII)",
      code: `#include "occ.hpp"
#include <vector>

int main() {
  occ::Runtime rt;                 // Manifest-driven discovery
  occ::Device dev(0);              // RAII device handle
  occ::Stream stream(dev);

  uint32_t n = 256;
  std::vector<float> a(n, 2.0f), b(n, 5.0f), out(n);
  occ::Buffer<float> d_a(dev, n), d_b(dev, n), d_out(dev, n);
  d_a.copy_from_host(stream, a);
  d_b.copy_from_host(stream, b);

  occ_payload_desc_t payload{ "{{TAG}}", ir_bytes, ir_size, nullptr };
  occ::Module mod(dev, payload);
  auto kernel = mod.kernel("vec_add");

  occ_launch_config_t cfg{ 4,1,1, 64,1,1, 0, nullptr };
  void* args[] = { d_a.raw_addr(), d_b.raw_addr(), d_out.raw_addr(), &n };
  kernel.launch(stream, cfg, args, 4);
  d_out.copy_to_host(stream, out);
  stream.sync();
}`,
    },
    python: {
      title: "vec_add_dlpack.py (Zero-Copy NumPy)",
      code: `import numpy as np
from opencompute import LaunchConfig, PayloadDesc, Runtime

VEC_ADD_IR = """OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
"""

with Runtime() as rt, rt.create_device(0) as dev, dev.create_stream() as s:
    n = 1024
    a = np.linspace(0, 10, n, dtype=np.float32)
    b = np.linspace(1, 5, n, dtype=np.float32)
    with dev.alloc((n,)) as da, dev.alloc((n,)) as db, dev.alloc((n,)) as dout:
        da.copy_from_bytes(s, a)
        db.copy_from_bytes(s, b)
        with dev.load_bundle([PayloadDesc("{{TAG}}", VEC_ADD_IR.encode())]) as mod:
            with mod.kernel("vec_add") as k:
                k.launch(s, LaunchConfig(grid=(8, 1, 1), block=(128, 1, 1)), [da, db, dout, n])
        s.sync()
        out_np = np.from_dlpack(dout)  # Zero-copy DLPack view!`,
    },
    rust: {
      title: "examples/vec_add.rs",
      code: `use occ::{LaunchConfig, Runtime};
use std::ffi::c_void;

fn main() -> occ::Result<()> {
    let rt = Runtime::init()?;
    let dev = rt.create_device(0)?;
    let stream = dev.create_stream()?;

    let mut n: u32 = 256;
    let mut d_a = dev.alloc::<f32>(n as usize)?;
    let mut d_b = dev.alloc::<f32>(n as usize)?;
    let mut d_out = dev.alloc::<f32>(n as usize)?;

    let module = dev.load_module("{{TAG}}", VEC_ADD_IR.as_bytes())?;
    let kernel = module.kernel("vec_add")?;

    let mut args = [
        d_a.as_arg_ptr(),
        d_b.as_arg_ptr(),
        d_out.as_arg_ptr(),
        (&mut n as *mut u32) as *mut c_void,
    ];
    unsafe { kernel.launch(&stream, LaunchConfig::linear(n, 64), &mut args)? };
    stream.synchronize()
}`,
    },
    go: {
      title: "examples/main.go",
      code: `package main

import (
  "unsafe"
  "github.com/opencompute-core/occ"
)

func main() {
  _, _ = occ.Init()
  defer occ.Shutdown()

  dev, _ := occ.CreateDevice(0)
  defer dev.Close()
  stream, _ := dev.CreateStream()
  defer stream.Close()

  n := uint32(128)
  dA, _ := dev.Malloc(int(n) * 4)
  dB, _ := dev.Malloc(int(n) * 4)
  dOut, _ := dev.Malloc(int(n) * 4)
  mod, _ := dev.LoadModule("{{TAG}}", []byte(vecAddIR))
  k, _ := mod.Kernel("vec_add")

  cfg := occ.LaunchConfig{GridX: 2, GridY: 1, GridZ: 1, BlockX: 64, BlockY: 1, BlockZ: 1}
  _ = k.Launch(stream, cfg, []unsafe.Pointer{dA.ArgPtr(), dB.ArgPtr(), dOut.ArgPtr(), unsafe.Pointer(&n)})
  _ = stream.Synchronize()
}`,
    },
  };

  function getBuildCommand(lang, os, backend) {
    const manifestNote =
      backend === "custom"
        ? os === "windows"
          ? '\n$env:OCC_MANIFEST_DIRS = "C:\\path\\to\\my_manifests"'
          : '\nexport OCC_MANIFEST_DIRS=/path/to/my_manifests'
        : os === "windows"
          ? '\n$env:OCC_MANIFEST_DIRS = "$PWD\\build\\bin\\Release\\manifests"'
          : '\nexport OCC_MANIFEST_DIRS="$PWD/build/bin/manifests"';

    const buildLine =
      os === "windows"
        ? 'cmake -S . -B build -G "Visual Studio 17 2022" -A x64\ncmake --build build --config Release'
        : 'cmake -S . -B build -DCMAKE_BUILD_TYPE=Release\ncmake --build build -j';

    const runMap = {
      c: os === "windows" ? "ctest --test-dir build -C Release --output-on-failure" : "ctest --test-dir build --output-on-failure",
      cpp: os === "windows" ? ".\\build\\bin\\Release\\test_cpp_binding.exe" : "./build/bin/test_cpp_binding",
      python:
        os === "windows"
          ? '$env:PYTHONPATH = "$PWD\\bindings\\python"\npython bindings/python/examples/vec_add_dlpack.py'
          : 'PYTHONPATH=bindings/python python3 bindings/python/examples/vec_add_dlpack.py',
      rust: "cargo run --manifest-path bindings/rust/Cargo.toml --example vec_add",
      go: "cd bindings/go && go run ./examples",
    };

    const backendHint =
      backend === "portable_ir"
        ? " # selects occ.pir.v1 / portable_ir"
        : backend === "custom"
          ? " # loads your external ICD manifest"
          : " # runs spec reference CPU provider";

    return `${buildLine}${manifestNote}\n${runMap[lang]}${backendHint}`;
  }

  function updateMatrix() {
    const tagMap = { ref_cpu: "occ.ir.v1", portable_ir: "occ.pir.v1", custom: "x.my_accel.isa" };
    const sample = CODE_SAMPLES[matrixState.lang];
    document.getElementById("cmdTitle").textContent =
      `Build & Run (${matrixState.os.toUpperCase()} · ${matrixState.backend})`;
    document.getElementById("cmdCode").textContent =
      getBuildCommand(matrixState.lang, matrixState.os, matrixState.backend);
    document.getElementById("srcTitle").textContent = sample.title;
    document.getElementById("srcCode").textContent =
      sample.code.replaceAll("{{TAG}}", tagMap[matrixState.backend]);
  }

  document.querySelectorAll(".pill-row").forEach((row) => {
    const group = row.getAttribute("data-group");
    row.querySelectorAll(".pill").forEach((pill) => {
      pill.addEventListener("click", () => {
        row.querySelectorAll(".pill").forEach((p) => p.classList.remove("active"));
        pill.classList.add("active");
        matrixState[group] = pill.getAttribute("data-value");
        updateMatrix();
      });
    });
  });
  updateMatrix();

  // -------------------------------------------------------------------------
  // 5. Interactive 5-Layer Architecture Explorer
  // -------------------------------------------------------------------------
  const ARCH_LAYERS = {
    bindings: {
      title: "05 — Language Bindings & Zero-Copy DLPack",
      desc: "Thin, idiomatic wrappers bind strictly to `occ.h` with zero vendor-specific assumptions. Python Buffers implement `__dlpack__` and `__dlpack_device__` for zero-copy interchange with NumPy, PyTorch, and JAX.",
      chips: ["bindings/cpp/occ.hpp", "bindings/python/opencompute", "bindings/rust/occ", "bindings/go/occ.go"],
      snippet: `// Zero-copy DLPack export in Python Buffer
def __dlpack__(self, stream=None):
    return make_dlpack_capsule(
        data_ptr=int(self._ptr.value),
        shape=self.shape,
        dtype_code=DLDataTypeCode.kDLFloat,
        bits=self.itemsize * 8,
    )`,
    },
    abi: {
      title: "04 — Frozen Core C ABI & p_next Extensions",
      desc: "OCC v1.0 freezes opaque handles, status codes, and payload envelopes in `include/occ/occ.h`. Optional capabilities evolve cleanly through cycle-guarded `occ_ext_header_t` chains (`required` vs. advisory).",
      chips: ["include/occ/occ.h", "include/occ/occ_ext.h", "OCC_API_VERSION_1_0", "occ_validate_ext_chain()"],
      snippet: `typedef struct occ_ext_header_t {
    uint32_t struct_type;               // Registered or x.* namespace ID
    uint32_t required;                  // 1 = fail with UNSUPPORTED if unknown
    const struct occ_ext_header_t* p_next;
} occ_ext_header_t;`,
    },
    runtime: {
      title: "03 — Runtime Services & Multi-Payload Router",
      desc: "Provider-agnostic runtime services sit above every bound plug-in: monotonic timing events, reusable block memory pools, capture/replay execution graphs, and deterministic multi-payload fallback selection.",
      chips: ["event_manager.c", "memory_pool.c", "capture_graph.c", "payload_router.c"],
      snippet: `// Deterministic fallback across a prioritized payload bundle
for (size_t i = 0; i < payload_count; ++i) {
    occ_status_t st = occ_module_load_payload(dev, &payloads[i], &mod);
    if (st == OCC_SUCCESS) { *out_selected_index = i; return OCC_SUCCESS; }
    if (st != OCC_ERROR_INCOMPATIBLE_PAYLOAD) return st;
}`,
    },
    compiler: {
      title: "02 — Compiler & Composable IR Pass Pipeline",
      desc: "Progressive lowering transforms portable `occ.ir.v1` kernels through pluggable passes—validating syntax, fusing MUL+ADD into FMA, encoding binary `occ.pir.v1` bytecode, or emitting MLIR/StableHLO dialect text.",
      chips: ["ir.validate", "ir.fuse_fma", "ir.lower_pir", "ir.emit_mlir"],
      snippet: `// Pattern match: MUL r_tmp a b ; ADD r_dst r_tmp c  -->  FMA r_dst a b c
module attributes {occ.version = "1.0"} {
  func.func @fma_demo(%a: !occ.arg, %b: !occ.arg, %c: !occ.arg) {
    %r4 = math.fma %r0, %r1, %r2 : f32
    return
  }
}`,
    },
    plugins: {
      title: "01 — Manifest-Driven Plug-In ICDs",
      desc: "The loader scans `OCC_MANIFEST_DIRS` and standard system/user folders for JSON manifests, dynamically resolves each shared library, and invokes the single entry point `occ_plugin_bind`. Zero vendor names are compiled into the core.",
      chips: ["occ_plugin.h", "occ_plugin_bind", "acquire_table()", "ref_cpu & portable_ir"],
      snippet: `/* Single discovery entry point exported by ANY conforming plug-in */
OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(
    uint32_t host_abi_version,
    const occ_ext_header_t* p_next,
    const occ_plugin_vtable_t** out_vtable
);`,
    },
  };

  function renderArch(key) {
    const info = ARCH_LAYERS[key];
    if (!info) return;
    const chips = info.chips.map((c) => `<span class="chip">${c}</span>`).join("");
    document.getElementById("archDetail").innerHTML = `
      <h3>${info.title}</h3>
      <p>${info.desc}</p>
      <div class="arch-chips">${chips}</div>
      <pre><code>${info.snippet.replace(/</g, "&lt;").replace(/>/g, "&gt;")}</code></pre>
    `;
  }

  document.querySelectorAll(".arch-layer").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".arch-layer").forEach((b) => {
        b.classList.remove("active");
        b.setAttribute("aria-selected", "false");
      });
      btn.classList.add("active");
      btn.setAttribute("aria-selected", "true");
      renderArch(btn.getAttribute("data-layer"));
    });
  });
  renderArch("bindings");

  // -------------------------------------------------------------------------
  // 6. Workloads & Use Cases Tabs
  // -------------------------------------------------------------------------
  const USE_CASES = {
    ai: {
      title: "AI Training & Low-Latency Inference",
      body: "Ship quantized FP8/FP4 microscaling descriptors via RFC-0001 while keeping a deterministic portable fallback for CI and CPU validation.",
      bullets: [
        "Block-scaled FP8 (E4M3/E5M2) and FP4 (E2M1) via p_next extension",
        "Vendor-tuned GEMM and Flash-style kernels exposed via math.linalg.v1",
        "Capture/replay graphs eliminate host launch overhead in decode loops",
      ],
      code: `occ_ext_fp8_scaling_t fp8 = {
  .header = { OCC_EXT_TYPE_FP8_SCALING, /*required=*/0, NULL },
  .element_format = 0, // FP8_E4M3
  .block_size = 32,
  .global_scale = 1.0f,
};`,
    },
    hpc: {
      title: "HPC, Physics & Digital Twins",
      body: "Run multi-device scientific simulations over portable IR and versioned collective tables with strict stream ordering guarantees.",
      bullets: [
        "In-stream FIFO and host visibility litmus tests enforced by conformance",
        "Multi-rank sum reductions via comm.collective.v1 (RFC-0003)",
        "High-resolution timing events and memory pool reuse stats",
      ],
      code: `occ_comm_collective_v1_t* comm = NULL;
occ_acquire_table(dev, "comm.collective.v1", 1, NULL, (void**)&comm);
comm->allreduce_f32(stream, count, d_send, d_recv, world_size);`,
    },
    silicon: {
      title: "Custom Silicon & NPU Bring-Up",
      body: "Bring up a brand-new accelerator in hours using `src/plugins/plugin_template/`. Plug directly into existing C, C++, Python, Rust, and Go apps without touching OCC core.",
      bullets: [
        "Export exactly one symbol: occ_plugin_bind",
        "Register capabilities declaratively via provider-manifest.schema.json",
        "Certify with unmodified CTest + pytest conformance suites",
      ],
      code: `# Validate your external provider with zero core rebuild
OCC_MANIFEST_DIRS=/opt/my_npu/manifests \\
  ctest --test-dir build -C Release --output-on-failure`,
    },
    dlpack: {
      title: "Zero-Copy Framework Interop (DLPack)",
      body: "Pass OCC device buffers directly to NumPy, PyTorch, or JAX via standard `dltensor` PyCapsules—zero extra copies, zero serialization.",
      bullets: [
        "Built-in __dlpack__ and __dlpack_device__ on occ.Buffer",
        "Compatible with numpy.from_dlpack() out of the box",
        "Safe capsule lifetime management via DLManagedTensor deleter",
      ],
      code: `with dev.alloc((1024,), itemsize=4) as d_out:
    kernel.launch(stream, cfg, [d_a, d_b, d_out, 1024])
    stream.sync()
    tensor = np.from_dlpack(d_out)  # zero-copy view`,
    },
  };

  function renderUseCase(key) {
    const u = USE_CASES[key];
    if (!u) return;
    document.getElementById("usecasePanel").innerHTML = `
      <div>
        <h3>${u.title}</h3>
        <p>${u.body}</p>
        <ul>${u.bullets.map((b) => `<li>${b}</li>`).join("")}</ul>
      </div>
      <pre><code>${u.code.replace(/</g, "&lt;").replace(/>/g, "&gt;")}</code></pre>
    `;
  }

  document.querySelectorAll(".utab").forEach((tab) => {
    tab.addEventListener("click", () => {
      document.querySelectorAll(".utab").forEach((t) => t.classList.remove("active"));
      tab.classList.add("active");
      renderUseCase(tab.getAttribute("data-tab"));
    });
  });
  renderUseCase("ai");

  // -------------------------------------------------------------------------
  // 7. Interactive Multi-Payload & p_next Dispatch Simulator
  // -------------------------------------------------------------------------
  const BUNDLE = ["x.accel.isa.v2", "occ.pir.v1", "occ.ir.v1"];

  function runSimulation() {
    const providerId = (document.getElementById("simProviderId").value || "x.custom.provider").trim();
    const formats = Array.from(document.querySelectorAll(".sim-fmt:checked")).map((c) => c.value);
    const exts = Array.from(document.querySelectorAll(".sim-ext:checked")).map((c) => c.value);
    const reqExt = document.getElementById("simReqExt").value;
    const reqFlag = document.getElementById("simExtRequired").checked;

    const logs = [];
    logs.push(`[loader] Scanning manifest for provider_id="${providerId}"`);
    logs.push(`[loader] occ_plugin_bind(host_abi=1) -> OCC_SUCCESS`);

    let finalStatus = "OCC_SUCCESS";
    let summary = "";
    let ok = true;

    // 1. Validate p_next extension chain
    if (reqExt !== "none") {
      const supported = exts.includes(reqExt);
      logs.push(`[p_next] Inspecting "${reqExt}" (required=${reqFlag ? 1 : 0})`);
      if (supported) {
        logs.push(`[p_next] Provider recognizes "${reqExt}" -> ACCEPTED`);
      } else if (reqFlag) {
        logs.push(`[p_next] Unknown REQUIRED extension -> ABORT (OCC_ERROR_UNSUPPORTED)`);
        finalStatus = "OCC_ERROR_UNSUPPORTED";
        summary = `Rejected: missing required extension ${reqExt}`;
        ok = false;
      } else {
        logs.push(`[p_next] Unknown ADVISORY extension -> SKIPPED safely`);
      }
    } else {
      logs.push(`[p_next] Chain is NULL -> OK`);
    }

    // 2. Select payload from bundle
    if (ok) {
      let chosen = -1;
      for (let i = 0; i < BUNDLE.length; i++) {
        const tag = BUNDLE[i];
        if (formats.includes(tag)) {
          logs.push(`[bundle] [${i}] "${tag}" -> MATCHED & LOADED`);
          chosen = i;
          break;
        }
        logs.push(`[bundle] [${i}] "${tag}" -> OCC_ERROR_INCOMPATIBLE_PAYLOAD (trying fallback)`);
      }
      if (chosen >= 0) {
        summary = `Selected bundle[${chosen}] → ${BUNDLE[chosen]}`;
      } else {
        finalStatus = "OCC_ERROR_INCOMPATIBLE_PAYLOAD";
        summary = "No compatible payload format found in bundle";
        ok = false;
      }
    }

    const statusEl = document.getElementById("simStatus");
    statusEl.textContent = finalStatus;
    statusEl.className = `status-pill ${ok ? "ok" : "err"}`;
    document.getElementById("simSummary").textContent = summary;
    document.getElementById("simLog").textContent = logs.join("\n");

    const manifest = {
      schema_version: "1.0.0",
      provider_id: providerId,
      abi_version: 1,
      library_path: `./lib${providerId.replace(/[^a-z0-9]/gi, "_")}.so`,
      priority: 150,
      payload_formats: formats.length ? formats : ["occ.ir.v1"],
      extensions: exts.map((name) => ({ name, version: 1, tier: "EXP" })),
      tables: [{ name: "math.linalg.v1", version: 1 }],
    };
    document.getElementById("simManifest").textContent = JSON.stringify(manifest, null, 2);
  }

  document.getElementById("simRunBtn").addEventListener("click", runSimulation);
  document.querySelectorAll(".sim-fmt, .sim-ext, #simReqExt, #simExtRequired, #simProviderId")
    .forEach((el) => el.addEventListener("change", runSimulation));
  runSimulation();
})();

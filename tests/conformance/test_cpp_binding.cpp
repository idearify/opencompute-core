#include "occ.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

static const char* kVecAddIR = R"(OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
)";

int main() {
    occ::Runtime rt;
    assert(rt.device_count() >= 2);

    occ::Device dev(0);
    occ::Stream stream(dev);

    uint32_t n = 64;
    std::vector<float> a(n), b(n), out(n, 0.0f);
    for (uint32_t i = 0; i < n; ++i) {
        a[i] = static_cast<float>(i);
        b[i] = static_cast<float>(i * 4);
    }

    occ::Buffer<float> d_a(dev, n);
    occ::Buffer<float> d_b(dev, n);
    occ::Buffer<float> d_out(dev, n);
    d_a.copy_from_host(stream, a);
    d_b.copy_from_host(stream, b);

    occ_payload_desc_t payload{ "occ.ir.v1", kVecAddIR, std::char_traits<char>::length(kVecAddIR), nullptr };
    occ::Module mod(dev, payload);
    occ::Kernel k = mod.kernel("vec_add");

    occ_launch_config_t cfg{ 2, 1, 1, 32, 1, 1, 0, nullptr };
    void* args[] = { d_a.raw_addr(), d_b.raw_addr(), d_out.raw_addr(), &n };
    k.launch(stream, cfg, args, 4);

    d_out.copy_to_host(stream, out);
    stream.sync();

    for (uint32_t i = 0; i < n; ++i) {
        assert(std::fabs(out[i] - (a[i] + b[i])) < 1e-4f);
    }

    auto* linalg = dev.acquire_table<occ_math_linalg_v1_t>("math.linalg.v1");
    assert(linalg != nullptr && linalg->table_version == 1);

    std::cout << "test_cpp_binding PASSED (" << rt.device_info(0).provider_id << ")\n";
    return 0;
}

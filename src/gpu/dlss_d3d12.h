// NVIDIA DLSS Super Resolution. The code here is ours; the SDK of NVIDIA is not in this repository, because its licence is not one of open source. Whoever
// builds the engine and accepts that licence puts the SDK into external/dlss (see docs/DLSS.md); then CMake defines VXE_DLSS. Without it nothing changes.
#pragma once
#if defined(_WIN32) && defined(VXE_DLSS)
#include <d3d12.h>

#include <memory>
#include <string>

#include "upscale_d3d12.h"

namespace vxe::gpu {

class Dlss12 {
public:
    /** nullptr: no card of NVIDIA that can do it, no library, or a driver that is too old; the reason is told. */
    static std::unique_ptr<Dlss12> open(ID3D12Device* d, const std::wstring& libraries, const std::function<void(std::string)>& say);
    ~Dlss12();
    /** What is remembered for one picture. */
    void* make(ID3D12GraphicsCommandList* list, int w, int h, int outW, int outH);
    void drop(void* feature);
    bool run(void* feature, const Upscale& d, const Upscale12& r, ID3D12GraphicsCommandList* list, bool reset);
private:
    Dlss12() = default;
    ID3D12Device* dev = nullptr;
    void* parameters = nullptr;
    std::function<void(std::string)> say;
};

}  // namespace vxe::gpu
#endif

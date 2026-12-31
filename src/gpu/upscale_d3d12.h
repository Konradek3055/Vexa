// The upscalers of the makers of graphics cards, on Direct3D 12. Their libraries lie in the folder `upscalers` beside the program and are loaded when a
// picture asks for them; without them, or on a card that they do not know, the engine uses its own.
#pragma once
#ifdef _WIN32
#include <d3d12.h>

#include <functional>
#include <memory>
#include <string>

#include "between_d3d12.h"
#include "gpu.h"

namespace vxe::gpu {

/** The pictures of an Upscale as Direct3D has them; the inputs are readable by compute shaders, the output is an unordered access view. */
struct Upscale12 { ID3D12Resource *color, *depth, *motion, *mask, *out; };

class Upscalers12 {
public:
    Upscalers12(ID3D12Device* d, std::function<void(std::string)> say);
    ~Upscalers12();
    bool can(Upscaler u);
    std::string name(Upscaler u);
    std::string why(Upscaler u);                              // what is missing, when it cannot
    /** Records the work into the list, which afterwards has other descriptor heaps and shaders bound. `later` keeps things until the card is done. */
    bool run(Upscaler u, const Upscale& d, const Upscale12& r, ID3D12GraphicsCommandList* list, const std::function<void(std::function<void()>)>& later);
    /** The picture goes away, and what was remembered for it. */
    void forget(uint32_t picture, const std::function<void(std::function<void()>)>& later);

    int most(Between b);
    std::string name(Between b);
    std::string why(Between b);
    /** Records the work for `want` pictures between the last frame and this one; how many of them it was. `format`: DXGI_FORMAT of the picture. */
    int between(Between b, int want, const Betweens& d, int w, int h, const Between12& r, ID3D12GraphicsCommandList* list, const std::function<void(std::function<void()>)>& later);
    /** Nothing of the frames before is needed any more, nor the memory for it. */
    void stopBetween(const std::function<void(std::function<void()>)>& later);
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

}  // namespace vxe::gpu
#endif

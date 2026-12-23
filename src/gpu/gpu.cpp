// What the APIs share: formats, the cache of sets, the choice of an API.
#include "gpu.h"

#include <cstring>

namespace vxe::gpu {

const char* apiName(Api a) {
    switch (a) { case Api::Vulkan: return "Vulkan"; case Api::D3D12: return "Direct3D 12"; case Api::D3D11: return "Direct3D 11"; default: return "automatic"; }
}

FormatInfo formatInfo(Format f) {
    switch (f) {
        case Format::R8: return {1, 1};
        case Format::RG8: case Format::R16F: return {2, 1};
        case Format::RGBA16F: return {8, 1};
        case Format::RGBA32F: return {16, 1};
        case Format::BC1: case Format::SBC1: return {8, 4};
        case Format::BC3: case Format::SBC3: case Format::BC5: case Format::BC7: case Format::SBC7: case Format::ASTC4: case Format::SASTC4: return {16, 4};
        default: return {4, 1};
    }
}

Set* Device::set(int slot, const std::vector<View>& views) {
    Key k{slot, {}};
    k.v.reserve(views.size());
    for (const View& v : views) {
        const uint64_t id = v.buf ? (uint64_t)v.buf->id | (uint64_t)v.buf->version << 32 | 1ull << 63 : v.tex ? v.tex->id : 0;
        k.v.push_back(v.buf ? id : id | (uint64_t)(uint8_t)(v.mip + 1) << 40 | (uint64_t)(uint8_t)(v.layer + 1) << 48);
    }
    auto it = sets.find(k);
    if (it == sets.end()) {
        Set* s = makeSet(slot, views);
        s->slot = slot;
        s->views = views;
        it = sets.emplace(std::move(k), s).first;
    }
    it->second->frame = frameNo;
    return it->second;
}

void Device::forget(const Texture* t, const Buffer* b) {
    for (auto it = sets.begin(); it != sets.end();) {
        bool uses = false;
        for (const View& v : it->second->views) uses |= (t && v.tex == t) || (b && v.buf == b);
        if (uses) { dropSet(it->second); it = sets.erase(it); } else ++it;
    }
}

void Device::trimSets() {
    if (frameNo % 64) return;
    for (auto it = sets.begin(); it != sets.end();)
        if (it->second->frame + 120 < frameNo) { dropSet(it->second); it = sets.erase(it); } else ++it;
}

std::unique_ptr<Device> create(const Options& o, std::string& error) {
    std::vector<Api> order;
    if (o.api != Api::Auto) order = {o.api};
    else
#ifdef _WIN32
        order = {Api::D3D12, Api::Vulkan, Api::D3D11};
#else
        order = {Api::Vulkan};
#endif
    std::string all;
    for (Api a : order) {
        std::string e;
        std::unique_ptr<Device> d = a == Api::Vulkan ? createVulkan(o, e) : a == Api::D3D12 ? createD3D12(o, e) : createD3D11(o, e);
        if (d) { d->instead = all; return d; }
        all += (all.empty() ? "" : "; ") + std::string(apiName(a)) + ": " + e;
    }
    error = all;
    return nullptr;
}

#ifndef _WIN32
std::unique_ptr<Device> createD3D12(const Options&, std::string& error) { error = "only on Windows"; return nullptr; }
std::unique_ptr<Device> createD3D11(const Options&, std::string& error) { error = "only on Windows"; return nullptr; }
#endif

}  // namespace vxe::gpu

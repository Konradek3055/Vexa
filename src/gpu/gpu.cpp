// What the APIs share: formats, the cache of sets, the choice of an API.
#include "gpu.h"
#include <sstream>
#include <cstdlib>
#include <algorithm>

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

static std::string keyOf(const PipeDesc& d) {
    std::string k = std::string(d.vs) + "|" + d.ps + "|" + std::to_string((int)d.layout) + "," + std::to_string((int)d.depth) + "," + std::to_string((int)d.cull) + "," + std::to_string((int)d.cmp) + "," + std::to_string(d.depthWrite) + "," +
                    std::to_string((int)d.blend) + "," + std::to_string((int)d.topology) + "," + std::to_string(d.clampDepth + (d.samples > 1 ? 2 : 0)) + "," + std::to_string((int)(d.bias * 100)) + "," + std::to_string((int)(d.slopeBias * 100));
    for (Format f : d.color) k += "," + std::to_string((int)f);
    return k;
}

Pipeline* Device::pipeline(const PipeDesc& d) {
    const std::string k = keyOf(d);
    {
        std::unique_lock<std::mutex> l(pipeLock);
        auto it = pipes.find(k);
        while (it != pipes.end() && !it->second) { pipeMade.wait(l); it = pipes.find(k); }          // another thread is at it
        if (it != pipes.end()) return it->second.get();
        pipes[k] = nullptr;
    }
    std::unique_ptr<Pipeline> p;
    try { p = build(d); }
    catch (...) { { const std::lock_guard<std::mutex> l(pipeLock); pipes.erase(k); } pipeMade.notify_all(); throw; }
    Pipeline* r = p.get();
    { const std::lock_guard<std::mutex> l(pipeLock); pipes[k] = std::move(p); }
    pipeMade.notify_all();
    return r;
}

std::string Device::pipelineList() {
    std::vector<std::string> all;
    { const std::lock_guard<std::mutex> l(pipeLock); for (const auto& [k, p] : pipes) if (p) all.push_back(k); }
    std::sort(all.begin(), all.end());
    std::string o;
    for (const std::string& k : all) o += k + "\n";
    return o;
}

Warmer::Warmer(Device& d, const std::string& lines, bool rays) {
    std::stringstream in(lines);
    for (std::string l; std::getline(in, l) && list.size() < 1000;) {
        const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1);
        if (b == std::string::npos) continue;
        PipeDesc p;
        const std::string vs = l.substr(0, a), ps = l.substr(a + 1, b - a - 1);
        const auto known = [&](const std::string& n) -> const char* {
            const ShaderCode* s = findShader(n.c_str());
            const unsigned size = !s ? 0 : d.api() == Api::Vulkan ? s->spirvSize : d.api() == Api::D3D12 ? s->dxilSize : s->dxbcSize;
            return size && (n.find("Ray") == std::string::npos || (rays && d.caps().rayQuery)) ? s->name : nullptr;
        };
        if (!(p.vs = known(vs))) continue;
        if (!ps.empty() && !(p.ps = known(ps))) continue;
        std::vector<int> n;
        std::stringstream num(l.substr(b + 1));
        for (std::string x; std::getline(num, x, ',');) n.push_back(std::atoi(x.c_str()));
        if (n.size() < 10 || n.size() > 18) continue;
        const auto in_ = [&](size_t i, int most) { return n[i] >= 0 && n[i] <= most; };
        bool good = in_(0, 4) && in_(1, (int)Format::Count - 1) && in_(2, 2) && in_(3, 5) && in_(5, 5) && in_(6, 1) && in_(7, 3);
        for (size_t i = 10; i < n.size(); i++) { good &= in_(i, (int)Format::Count - 1); if (good) p.color.push_back((Format)n[i]); }
        if (!good) continue;
        p.layout = (Layout)n[0]; p.depth = (Format)n[1]; p.cull = (Cull)n[2]; p.cmp = (Cmp)n[3]; p.depthWrite = n[4] != 0; p.blend = (Blend)n[5]; p.topology = (Topology)n[6]; p.clampDepth = n[7] & 1; p.samples = n[7] & 2 ? 4 : 1; p.bias = (float)n[8] / 100; p.slopeBias = (float)n[9] / 100;
        list.push_back(p);
    }
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 2u, 9u) - 1 && i < list.size(); i++) threads.emplace_back([this, &d] {
        for (size_t k; !stop && (k = next++) < list.size();) { try { d.pipeline(list[k]); } catch (...) {} ready++; }             // what cannot be made is told when it is needed
    });
}
Warmer::~Warmer() { stop = true; for (std::thread& t : threads) t.join(); }

}  // namespace vxe::gpu

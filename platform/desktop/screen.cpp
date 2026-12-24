#include "screen.h"
#include "settings.h"
#include <fstream>
#include <iterator>

#ifndef __ANDROID__
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif
#endif
#include <imgui.h>

#include <algorithm>
#include <cstring>

#if !defined(_WIN32) && !defined(__ANDROID__)
// from vulkan_core.h, which GLFW does not need
extern "C" int glfwCreateWindowSurface(void* instance, GLFWwindow* window, const void* allocator, uint64_t* surface);
#endif

namespace vxe {

using namespace gpu;

Api apiFrom(const std::string& n) { return n == "vulkan" ? Api::Vulkan : n == "d3d12" ? Api::D3D12 : n == "d3d11" ? Api::D3D11 : Api::Auto; }

#ifndef __ANDROID__
GLFWwindow* makeWindow(int w, int h, const char* title) {
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    return glfwCreateWindow(w, h, title, nullptr, nullptr);
}

std::unique_ptr<Device> makeDevice(GLFWwindow* win, Api api, std::string& error) {
    Options o;
    o.api = api;
    o.debug = getenv("VXE_GPU_DEBUG") != nullptr;
    o.software = getenv("VXE_GPU_SOFTWARE") != nullptr;
    if (std::ifstream f(userFolder() / "shaders_vulkan.bin", std::ios::binary); f && api != Api::D3D11 && api != Api::D3D12) o.cache.assign(std::istreambuf_iterator<char>(f), {});
    if (win) {
        glfwGetFramebufferSize(win, &o.window.w, &o.window.h);
#ifdef _WIN32
        o.window.native = glfwGetWin32Window(win);
#else
        uint32_t n = 0;
        const char** ext = glfwGetRequiredInstanceExtensions(&n);
        if (!ext) { error = "this system has no Vulkan"; return nullptr; }
        o.window.extensions.assign(ext, ext + n);
        o.window.surface = [win](void* instance) { uint64_t s = 0; return glfwCreateWindowSurface(instance, win, nullptr, &s) == 0 ? s : 0; };
#endif
    }
    return create(o, error);
}

#endif

// ---------------------------------------------------------------------------------------------- Dear ImGui

UiRenderer::UiRenderer(Device& d) : dev(d) {
    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = "vxengine";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
}

UiRenderer::~UiRenderer() {
    for (ImTextureData* t : ImGui::GetPlatformIO().Textures) if (t->TexID != ImTextureID_Invalid) {
        dev.destroy((Texture*)(intptr_t)t->TexID);
        t->SetTexID(ImTextureID_Invalid);
        t->SetStatus(ImTextureStatus_WantCreate);           // the next device makes it again
    }
    if (verts) dev.destroy(verts);
    if (index) dev.destroy(index);
}

void UiRenderer::draw(ImDrawData* data, Texture* target) {
    static_assert(sizeof(ImDrawVert) == 20 && sizeof(ImDrawIdx) == 2);
    if (data->Textures) for (ImTextureData* t : *data->Textures) {
        if (t->Status == ImTextureStatus_OK) continue;
        auto* old = (Texture*)(intptr_t)t->TexID;
        if (t->Status == ImTextureStatus_WantCreate) {
            t->SetTexID((ImTextureID)(intptr_t)dev.texture({t->Width, t->Height, Format::RGBA8, 1, 1, SAMPLED, false, "interface"}, t->GetPixels()));
            t->SetStatus(ImTextureStatus_OK);
        } else if (t->Status == ImTextureStatus_WantUpdates) {
            const ImTextureRect& r = t->UpdateRect;
            std::vector<uint8_t> px((size_t)r.w * r.h * 4);
            for (int y = 0; y < r.h; y++) memcpy(&px[(size_t)y * r.w * 4], t->GetPixelsAt(r.x, r.y + y), (size_t)r.w * 4);
            dev.update(old, 0, 0, r.x, r.y, r.w, r.h, px.data());
            t->SetStatus(ImTextureStatus_OK);
        } else if (t->Status == ImTextureStatus_WantDestroy && t->UnusedFrames > 2) {
            if (old) dev.destroy(old);
            t->SetTexID(ImTextureID_Invalid);
            t->SetStatus(ImTextureStatus_Destroyed);
        }
    }
    PassDesc p;
    p.color = {{target, 0, 0, Load::Clear, {0.06f, 0.07f, 0.08f, 1}}};
    p.name = "interface";
    for (const ImDrawList* l : data->CmdLists) for (const ImDrawCmd& c : l->CmdBuffer) {
        if (c.UserCallback) continue;
        auto* t = (Texture*)(intptr_t)c.GetTexID();                                    // pictures drawn in this frame: views, thumbnails
        if (t && (t->d.use & TARGET) && std::find(p.reads.begin(), p.reads.end(), t) == p.reads.end()) p.reads.push_back(t);
    }
    struct Pass { Device& d; Pass(Device& x, const PassDesc& q) : d(x) { d.pass(q); } ~Pass() { d.endPass(); } } pass(dev, p);
    if (data->TotalVtxCount < 1 || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0) return;
    std::vector<ImDrawVert> v;
    std::vector<ImDrawIdx> ix;
    v.reserve((size_t)data->TotalVtxCount);
    ix.reserve((size_t)data->TotalIdxCount + 1);
    for (const ImDrawList* l : data->CmdLists) { v.insert(v.end(), l->VtxBuffer.begin(), l->VtxBuffer.end()); ix.insert(ix.end(), l->IdxBuffer.begin(), l->IdxBuffer.end()); }
    if (ix.size() & 1) ix.push_back(0);
    auto fit = [&](Buffer*& b, size_t& cap, BufUse use, uint32_t stride, const void* src, size_t bytes) {
        if (!b || cap < bytes) { if (b) dev.destroy(b); cap = bytes + bytes / 2 + 4096; cap -= cap % 20; b = dev.buffer(use, cap, stride, nullptr, true); }
        dev.update(b, src, bytes);
    };
    fit(verts, vertCap, BufUse::Vertex, 20, v.data(), v.size() * 20);
    fit(index, indexCap, BufUse::Index, 2, ix.data(), ix.size() * 2);
    PipeDesc d;
    d.vs = "flatVs"; d.ps = "flatPs"; d.layout = Layout::Flat; d.color = {target->d.format}; d.blend = Blend::Alpha;
    dev.bind(dev.pipeline(d));
    dev.vertices(verts);
    dev.indices(index, false);
    const ImVec2 off = data->DisplayPos, size = data->DisplaySize, sc = data->FramebufferScale;
    int vtx = 0, idx = 0;
    const Texture* last = nullptr;
    for (const ImDrawList* l : data->CmdLists) {
        for (const ImDrawCmd& c : l->CmdBuffer) {
            if (c.UserCallback) { if (c.UserCallback != ImDrawCallback_ResetRenderState) c.UserCallback(l, &c); continue; }
            const int x0 = (int)((c.ClipRect.x - off.x) * sc.x), y0 = (int)((c.ClipRect.y - off.y) * sc.y), x1 = (int)((c.ClipRect.z - off.x) * sc.x), y1 = (int)((c.ClipRect.w - off.y) * sc.y);
            if (x1 <= x0 || y1 <= y0) continue;
            auto* t = (Texture*)(intptr_t)c.GetTexID();
            if (!t) t = dev.white();
            if (t != last) {
                const float k[8] = {2 / size.x, -2 / size.y, -1 - off.x * 2 / size.x, 1 + off.y * 2 / size.y, 1, 0, t->d.format == Format::SRGBA8 ? 1.0f : 0.0f, 1};
                dev.constants(1, k, sizeof k);
                dev.bind(dev.set(1, {t}));
                last = t;
            }
            dev.scissor(x0, y0, x1 - x0, y1 - y0);
            dev.drawIndexed((int)c.ElemCount, idx + (int)c.IdxOffset, vtx + (int)c.VtxOffset);
        }
        vtx += l->VtxBuffer.Size;
        idx += l->IdxBuffer.Size;
    }
}

// ---------------------------------------------------------------------------------------------- pictures

#ifndef __ANDROID__
Shots::Shots(Api api) {
    std::string e;
    dev = makeDevice(nullptr, api, e);
    if (dev) renderer = std::make_unique<SceneRenderer>(*dev);
    else fprintf(stderr, "No pictures: %s\n", e.c_str());
}
Shots::~Shots() = default;

std::vector<uint8_t> Shots::take(Engine& eng, int w, int h) {
    std::vector<uint8_t> px;
    if (!dev || w < 1 || h < 1) return px;
    ViewState v;
    SceneAssets a;
    Texture* t = dev->texture({w, h, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "picture"});
    // several times the same moment: edges, shadows and reflections come together over frames
    for (int i = 0; i < 12; i++) { if (!dev->begin(false)) break; renderer->draw(v, a, eng.frameData(), eng.meshes(), eng.textures(), t); dev->end(); }
    dev->read(t, px);
    renderer->drop(v);
    renderer->drop(a);
    dev->destroy(t);
    for (auto& m : dev->messages) fprintf(stderr, "! %s\n", m.c_str());
    dev->messages.clear();
    return px;
}

#endif

}  // namespace vxe

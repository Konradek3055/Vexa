// Direct3D 11: for older graphics cards and drivers on Windows. No lists and no barriers – the driver looks after them.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <chrono>
#include <windows.h>
#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <stdexcept>

#include "gpu.h"

namespace vxe::gpu {

namespace {

using Microsoft::WRL::ComPtr;

void check(HRESULT r, const char* what) {
    if (SUCCEEDED(r)) return;
    char t[160];
    snprintf(t, sizeof t, "%s failed (0x%08lx)", what, (unsigned long)r);
    throw std::runtime_error(t);
}

DXGI_FORMAT dxgi(Format f) {
    switch (f) {
        case Format::R8: return DXGI_FORMAT_R8_UNORM;
        case Format::RG8: return DXGI_FORMAT_R8G8_UNORM;
        case Format::RGBA8: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case Format::SRGBA8: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case Format::BGRA8: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case Format::RGB10A2: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case Format::RG11B10F: return DXGI_FORMAT_R11G11B10_FLOAT;
        case Format::R16F: return DXGI_FORMAT_R16_FLOAT;
        case Format::RG16F: return DXGI_FORMAT_R16G16_FLOAT;
        case Format::RGBA16F: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case Format::R32F: return DXGI_FORMAT_R32_FLOAT;
        case Format::RGBA32F: return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case Format::D32F: return DXGI_FORMAT_R32_TYPELESS;
        case Format::BC1: return DXGI_FORMAT_BC1_UNORM;
        case Format::SBC1: return DXGI_FORMAT_BC1_UNORM_SRGB;
        case Format::BC3: return DXGI_FORMAT_BC3_UNORM;
        case Format::SBC3: return DXGI_FORMAT_BC3_UNORM_SRGB;
        case Format::BC5: return DXGI_FORMAT_BC5_UNORM;
        case Format::BC7: return DXGI_FORMAT_BC7_UNORM;
        case Format::SBC7: return DXGI_FORMAT_BC7_UNORM_SRGB;
        default: return DXGI_FORMAT_UNKNOWN;
    }
}

struct Tex : Texture {
    ComPtr<ID3D11Texture2D> res;
    std::map<uint32_t, ComPtr<ID3D11RenderTargetView>> rtv;
    std::map<uint32_t, ComPtr<ID3D11DepthStencilView>> dsv;
    std::map<uint32_t, ComPtr<ID3D11ShaderResourceView>> srv;
};
struct Buf : Buffer { ComPtr<ID3D11Buffer> res; ComPtr<ID3D11ShaderResourceView> srv; };
struct Pipe : Pipeline {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> in;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11RasterizerState> raster;
    bool lines = false;
    Layout layout = Layout::None;
};
struct SetX : Set { std::vector<ID3D11ShaderResourceView*> v; };

class D3D11Device : public Device {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGIFactory2> factory;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID3D11InfoQueue> info;
    ComPtr<ID3D11Buffer> consts[3];
    ComPtr<ID3D11SamplerState> samplers[6];
    Tex* back = nullptr;
    Window window;
    bool swapStale = false, tearing = false;
    std::vector<Tex*> textures;
    std::vector<Buf*> buffers;
    const Pipe* bound = nullptr;
    Buf* stream[2] = {};
    size_t streamAt[2] = {};
    bool streamsDirty = false;
    struct Times { ComPtr<ID3D11Query> whole; std::vector<ComPtr<ID3D11Query>> at; std::vector<std::string> names; size_t used = 0; bool asked = false; } times_[4];
    int turn = 0;

public:
    Api api() const override { return Api::D3D11; }

    explicit D3D11Device(const Options& o) : window(o.window) {
        HMODULE d11 = LoadLibraryA("d3d11.dll");
        auto make = d11 ? (PFN_D3D11_CREATE_DEVICE)(void*)GetProcAddress(d11, "D3D11CreateDevice") : nullptr;
        if (!make) throw std::runtime_error("Direct3D 11 is not installed");
        const D3D_FEATURE_LEVEL want[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        const D3D_DRIVER_TYPE type = o.software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
        HRESULT r = E_FAIL;
        for (int skip = 0; skip < 2 && FAILED(r); skip++) for (UINT flags : {o.debug ? (UINT)D3D11_CREATE_DEVICE_DEBUG : 0u, 0u}) {
            r = make(nullptr, type, nullptr, flags, want + skip, 2 - (UINT)skip, D3D11_SDK_VERSION, dev.ReleaseAndGetAddressOf(), nullptr, ctx.ReleaseAndGetAddressOf());
            if (SUCCEEDED(r)) break;
        }
        check(r, "D3D11CreateDevice");
        ComPtr<IDXGIDevice> dd;
        ComPtr<IDXGIAdapter> ad;
        check(dev.As(&dd), "IDXGIDevice");
        check(dd->GetAdapter(ad.GetAddressOf()), "GetAdapter");
        check(ad->GetParent(IID_PPV_ARGS(factory.GetAddressOf())), "IDXGIFactory2");
        DXGI_ADAPTER_DESC desc;
        ad->GetDesc(&desc);
        char name[256];
        WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof name, nullptr, nullptr);
        name[255] = 0;
        cap.device = name;
        cap.software = o.software;
        cap.bc = true;
        cap.maxTexture = 16384;
        cap.memory = desc.DedicatedVideoMemory ? desc.DedicatedVideoMemory : desc.SharedSystemMemory / 2;
        cap.maxAnisotropy = 16;
        { UINT a = 0, b = 0; cap.maxSamples = SUCCEEDED(dev->CheckMultisampleQualityLevels(DXGI_FORMAT_R16G16B16A16_FLOAT, 8, &a)) && a && SUCCEEDED(dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, 8, &b)) && b ? 8 : 4; }
        if (o.debug) {
            dev.As(&info);
            if (!info) messages.push_back("the Direct3D 11 debug layer is not installed");
            else {
                D3D11_MESSAGE_SEVERITY low[] = {D3D11_MESSAGE_SEVERITY_INFO};
                D3D11_INFO_QUEUE_FILTER f = {};
                f.DenyList.NumSeverities = 1; f.DenyList.pSeverityList = low;
                info->PushStorageFilter(&f);
            }
        }
        for (int i = 0; i < 3; i++) {
            const D3D11_BUFFER_DESC b = {i == 0 ? 4096u : i == 1 ? 1024u : 256u, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
            check(dev->CreateBuffer(&b, nullptr, consts[i].GetAddressOf()), "constants");
        }
        for (int i = 0; i < 6; i++) {
            D3D11_SAMPLER_DESC s = {};
            s.Filter = i == 0 ? D3D11_FILTER_ANISOTROPIC : i == 2 || i == 5 ? D3D11_FILTER_MIN_MAG_MIP_POINT : i == 3 ? D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            s.AddressU = s.AddressV = s.AddressW = i == 0 || i == 5 ? D3D11_TEXTURE_ADDRESS_WRAP : i == 4 ? D3D11_TEXTURE_ADDRESS_BORDER : D3D11_TEXTURE_ADDRESS_CLAMP;
            s.MaxAnisotropy = i == 0 ? 16 : 1;
            s.ComparisonFunc = i == 3 ? D3D11_COMPARISON_GREATER_EQUAL : D3D11_COMPARISON_NEVER;
            s.MaxLOD = D3D11_FLOAT32_MAX;
            check(dev->CreateSamplerState(&s, samplers[i].GetAddressOf()), "a sampler");
        }
        const uint32_t px = 0xffffffff;
        dummy = texture({1, 1, Format::RGBA8, 1, 1, SAMPLED, false, "white"}, &px);
        if (window.native) makeSwapchain();
    }

    // ---- resources
    Texture* texture(const TexDesc& d, const void* data) override {
        auto t = std::make_unique<Tex>();
        t->d = d;
        t->id = nextId++;
        D3D11_TEXTURE2D_DESC x = {};
        x.Width = (UINT)d.w; x.Height = (UINT)d.h; x.MipLevels = (UINT)d.mips; x.ArraySize = (UINT)d.layers; x.SampleDesc.Count = (UINT)d.samples;
        x.Format = dxgi(d.format);
        if (x.Format == DXGI_FORMAT_UNKNOWN) throw std::runtime_error("this texture format does not exist in Direct3D");
        if (d.use & SAMPLED) x.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
        if (d.use & TARGET) x.BindFlags |= D3D11_BIND_RENDER_TARGET;
        if (d.use & DEPTH) x.BindFlags |= D3D11_BIND_DEPTH_STENCIL;
        if (d.cube) x.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
        std::vector<D3D11_SUBRESOURCE_DATA> sub;
        if (data) {
            const char* p = (const char*)data;
            const FormatInfo fi = formatInfo(d.format);
            for (int l = 0; l < d.layers; l++) for (int m = 0; m < d.mips; m++) {
                const int w = std::max(1, d.w >> m), h = std::max(1, d.h >> m);
                const UINT row = (UINT)((w + fi.block - 1) / fi.block * fi.bytes);
                sub.push_back({p, row, 0});
                p += (size_t)row * (size_t)((h + fi.block - 1) / fi.block);
            }
        }
        check(dev->CreateTexture2D(&x, data ? sub.data() : nullptr, t->res.GetAddressOf()), "a texture");
        textures.push_back(t.get());
        return t.release();
    }
    void update(Texture* tt, int mip, int layer, int x, int y, int w, int h, const void* data) override {
        auto* t = (Tex*)tt;
        const FormatInfo fi = formatInfo(t->d.format);
        const D3D11_BOX b = {(UINT)x, (UINT)y, 0, (UINT)(x + (w + fi.block - 1) / fi.block * fi.block), (UINT)(y + (h + fi.block - 1) / fi.block * fi.block), 1};
        ctx->UpdateSubresource(t->res.Get(), (UINT)(mip + layer * t->d.mips), &b, data, (UINT)((w + fi.block - 1) / fi.block * fi.bytes), 0);
    }
    Buffer* buffer(BufUse use, size_t size, uint32_t stride, const void* data, bool dynamic) override {
        auto b = std::make_unique<Buf>();
        b->size = size; b->stride = stride; b->use = use; b->dynamic = dynamic; b->id = nextId++;
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = (UINT)size;
        d.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
        d.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
        d.BindFlags = use == BufUse::Vertex ? D3D11_BIND_VERTEX_BUFFER : use == BufUse::Index ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_SHADER_RESOURCE;
        if (use == BufUse::Storage) { d.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; d.StructureByteStride = stride; }
        const D3D11_SUBRESOURCE_DATA s = {data, 0, 0};
        check(dev->CreateBuffer(&d, data ? &s : nullptr, b->res.GetAddressOf()), "a buffer");
        if (use == BufUse::Storage) check(dev->CreateShaderResourceView(b->res.Get(), nullptr, b->srv.GetAddressOf()), "a view of a buffer");
        buffers.push_back(b.get());
        return b.release();
    }
    void update(Buffer* bb, const void* data, size_t size) override {
        auto* b = (Buf*)bb;
        D3D11_MAPPED_SUBRESOURCE m;
        check(ctx->Map(b->res.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "Map");
        memcpy(m.pData, data, size);
        ctx->Unmap(b->res.Get(), 0);
    }
    void destroy(Texture* t) override {
        if (!t) return;
        forget(t, nullptr);
        textures.erase(std::remove(textures.begin(), textures.end(), (Tex*)t), textures.end());
        delete (Tex*)t;                     // the driver keeps what the GPU still needs
    }
    void destroy(Buffer* b) override {
        if (!b) return;
        forget(nullptr, b);
        buffers.erase(std::remove(buffers.begin(), buffers.end(), (Buf*)b), buffers.end());
        for (auto& s : stream) if (s == b) s = nullptr;
        delete (Buf*)b;
    }
    ID3D11ShaderResourceView* view(Tex* t, int mip, int layer) {
        auto& v = t->srv[(uint32_t)(mip + 1) | (uint32_t)(layer + 1) << 8];
        if (v) return v.Get();
        D3D11_SHADER_RESOURCE_VIEW_DESC d = {};
        d.Format = t->d.format == Format::D32F ? DXGI_FORMAT_R32_FLOAT : dxgi(t->d.format);
        const UINT from = mip >= 0 ? (UINT)mip : 0, count = mip >= 0 ? 1 : (UINT)t->d.mips;
        if (t->d.cube && layer < 0) { d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; d.TextureCube = {from, count}; }
        else if (t->d.layers > 1) { d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {from, count, layer >= 0 ? (UINT)layer : 0, layer >= 0 ? 1 : (UINT)t->d.layers}; }
        else if (t->d.samples > 1) d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        else { d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; d.Texture2D = {from, count}; }
        check(dev->CreateShaderResourceView(t->res.Get(), &d, v.GetAddressOf()), "a view of a texture");
        return v.Get();
    }
    Set* makeSet(int slot, const std::vector<View>& views) override {
        auto s = std::make_unique<SetX>();
        for (int i = 0; i < (slot ? MAT_VIEWS : PASS_VIEWS); i++) {
            const View v = i < (int)views.size() ? views[(size_t)i] : View();
            if (slot == 0 && i >= PASS_TEX) s->v.push_back(v.buf ? ((Buf*)v.buf)->srv.Get() : nullptr);
            else s->v.push_back(v.tex ? view((Tex*)v.tex, v.mip, v.layer) : nullptr);
        }
        return s.release();
    }
    void dropSet(Set* s) override { delete (SetX*)s; }

    std::unique_ptr<Pipeline> build(const PipeDesc& d) override {
        const ShaderCode *vs = findShader(d.vs), *ps = *d.ps ? findShader(d.ps) : nullptr;
        if (!vs || (*d.ps && !ps)) throw std::runtime_error(std::string("no shader ") + (vs ? d.ps : d.vs));
        auto p = std::make_unique<Pipe>();
        check(dev->CreateVertexShader(vs->dxbc, vs->dxbcSize, nullptr, p->vs.GetAddressOf()), d.vs);
        if (ps) check(dev->CreatePixelShader(ps->dxbc, ps->dxbcSize, nullptr, p->ps.GetAddressOf()), d.ps);
        auto el = [](const char* n, DXGI_FORMAT f, UINT s, UINT at) { return D3D11_INPUT_ELEMENT_DESC{n, 0, f, s, at, D3D11_INPUT_PER_VERTEX_DATA, 0}; };
        std::vector<D3D11_INPUT_ELEMENT_DESC> in;
        const DXGI_FORMAT F2 = DXGI_FORMAT_R32G32_FLOAT, F3 = DXGI_FORMAT_R32G32B32_FLOAT, F4 = DXGI_FORMAT_R32G32B32A32_FLOAT;
        if (d.layout == Layout::Mesh || d.layout == Layout::MeshSkin) in = {el("POSITION", F3, 0, 0), el("NORMAL", F3, 0, 12), el("TEXCOORD", F2, 0, 24)};
        if (d.layout == Layout::MeshSkin) { in.push_back(el("BLENDINDICES", F4, 1, 0)); in.push_back(el("BLENDWEIGHT", F4, 1, 16)); }
        if (d.layout == Layout::Flat) in = {el("POSITION", F2, 0, 0), el("TEXCOORD", F2, 0, 8), el("COLOR", DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16)};
        if (d.layout == Layout::Line) in = {el("POSITION", F3, 0, 0), el("COLOR", F4, 0, 12)};
        if (!in.empty()) check(dev->CreateInputLayout(in.data(), (UINT)in.size(), vs->dxbc, vs->dxbcSize, p->in.GetAddressOf()), "CreateInputLayout");
        D3D11_BLEND_DESC b = {};
        auto& t = b.RenderTarget[0];
        t.BlendEnable = d.blend != Blend::Off;
        const bool keep = d.blend == Blend::KeepAlpha || d.blend == Blend::KeepPremultiplied;
        t.SrcBlend = d.blend == Blend::Alpha || d.blend == Blend::KeepAlpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_ONE;
        t.DestBlend = d.blend == Blend::Add ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA;
        t.SrcBlendAlpha = keep ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE;
        t.DestBlendAlpha = keep ? D3D11_BLEND_ONE : t.DestBlend;
        t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        check(dev->CreateBlendState(&b, p->blend.GetAddressOf()), "CreateBlendState");
        D3D11_DEPTH_STENCIL_DESC ds = {};
        ds.DepthEnable = d.depth != Format::None && (d.cmp != Cmp::Always || d.depthWrite);
        ds.DepthWriteMask = d.depthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        const D3D11_COMPARISON_FUNC cmp[] = {D3D11_COMPARISON_ALWAYS, D3D11_COMPARISON_GREATER, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_EQUAL, D3D11_COMPARISON_LESS, D3D11_COMPARISON_LESS_EQUAL};
        ds.DepthFunc = cmp[(int)d.cmp];
        ds.FrontFace = ds.BackFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS};
        check(dev->CreateDepthStencilState(&ds, p->depth.GetAddressOf()), "CreateDepthStencilState");
        D3D11_RASTERIZER_DESC r = {};
        r.FillMode = D3D11_FILL_SOLID;
        r.CullMode = d.cull == Cull::Back ? D3D11_CULL_BACK : d.cull == Cull::Front ? D3D11_CULL_FRONT : D3D11_CULL_NONE;
        r.FrontCounterClockwise = TRUE;
        r.DepthBias = (INT)d.bias;
        r.SlopeScaledDepthBias = d.slopeBias;
        r.DepthClipEnable = !d.clampDepth;
        r.ScissorEnable = TRUE;
        r.MultisampleEnable = d.samples > 1;
        check(dev->CreateRasterizerState(&r, p->raster.GetAddressOf()), "CreateRasterizerState");
        p->lines = d.topology == Topology::Lines;
        p->layout = d.layout;
        return p;
    }

    // ---- the frame
    void stamp() {
        Times& t = times_[turn];
        if (t.used == t.at.size()) {
            const D3D11_QUERY_DESC q = {D3D11_QUERY_TIMESTAMP, 0};
            ComPtr<ID3D11Query> x;
            if (FAILED(dev->CreateQuery(&q, x.GetAddressOf()))) return;
            t.at.push_back(x);
        }
        ctx->End(t.at[t.used++].Get());
    }
    bool aside = false;                 // this frame is not for the window
    bool begin(bool forWindow) override {
        aside = !forWindow;
        if (window.native && !aside) { if (swapStale || !swap) makeSwapchain(); if (!back) return false; ready(); }
        for (int i = 0; i < 3; i++) { ID3D11Buffer* b = consts[i].Get(); ctx->VSSetConstantBuffers((UINT)i, 1, &b); ctx->PSSetConstantBuffers((UINT)i, 1, &b); }
        ID3D11SamplerState* s[6];
        for (int i = 0; i < 6; i++) s[i] = samplers[i].Get();
        ctx->VSSetSamplers(0, 6, s);
        ctx->PSSetSamplers(0, 6, s);
        bound = nullptr;
        streamsDirty = true;
        Times& t = times_[turn];
        if (t.asked) {
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
            if (ctx->GetData(t.whole.Get(), &dj, sizeof dj, 0) == S_OK && !dj.Disjoint && dj.Frequency) {
                std::vector<UINT64> v(t.used);
                bool all = true;
                for (size_t i = 0; i < t.used; i++) all &= ctx->GetData(t.at[i].Get(), &v[i], 8, 0) == S_OK;
                if (all) { passTimes.clear(); for (size_t i = 0; i < t.names.size() && i * 2 + 1 < t.used; i++) passTimes.push_back({t.names[i], (float)((double)(v[i * 2 + 1] - v[i * 2]) * 1000.0 / (double)dj.Frequency)}); }
            }
        }
        if (!t.whole) { const D3D11_QUERY_DESC q = {D3D11_QUERY_TIMESTAMP_DISJOINT, 0}; dev->CreateQuery(&q, t.whole.GetAddressOf()); }
        t.used = 0;
        t.names.clear();
        t.asked = t.whole != nullptr;
        if (t.whole) ctx->Begin(t.whole.Get());
        return true;
    }
    void pass(const PassDesc& d) override {
        // what is drawn to must not be read at the same time
        ID3D11ShaderResourceView* none[PASS_VIEWS + MAT_VIEWS] = {};
        ctx->VSSetShaderResources(0, PASS_VIEWS + MAT_VIEWS, none);
        ctx->PSSetShaderResources(0, PASS_VIEWS + MAT_VIEWS, none);
        times_[turn].names.push_back(d.name);
        stamp();
        ID3D11RenderTargetView* rt[8] = {};
        ID3D11DepthStencilView* ds = nullptr;
        int w = 0, h = 0;
        for (size_t i = 0; i < d.color.size(); i++) {
            const Target& c = d.color[i];
            auto* t = (Tex*)c.tex;
            auto& v = t->rtv[(uint32_t)c.mip | (uint32_t)c.layer << 8];
            if (!v) {
                D3D11_RENDER_TARGET_VIEW_DESC x = {};
                x.Format = dxgi(t->d.format);
                x.ViewDimension = t->d.layers > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DARRAY : t->d.samples > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
                if (t->d.layers > 1) x.Texture2DArray = {(UINT)c.mip, (UINT)c.layer, 1}; else if (t->d.samples == 1) x.Texture2D = {(UINT)c.mip};
                check(dev->CreateRenderTargetView(t->res.Get(), &x, v.GetAddressOf()), "a render target");
            }
            rt[i] = v.Get();
            w = std::max(1, t->d.w >> c.mip); h = std::max(1, t->d.h >> c.mip);
        }
        if (d.depth.tex) {
            auto* t = (Tex*)d.depth.tex;
            auto& v = t->dsv[(uint32_t)d.depth.mip | (uint32_t)d.depth.layer << 8 | (uint32_t)d.depthReadOnly << 24];
            if (!v) {
                D3D11_DEPTH_STENCIL_VIEW_DESC x = {};
                x.Format = DXGI_FORMAT_D32_FLOAT;
                x.Flags = d.depthReadOnly ? (UINT)D3D11_DSV_READ_ONLY_DEPTH : 0;
                x.ViewDimension = t->d.layers > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DARRAY : t->d.samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
                if (t->d.layers > 1) x.Texture2DArray = {(UINT)d.depth.mip, (UINT)d.depth.layer, 1}; else if (t->d.samples == 1) x.Texture2D = {(UINT)d.depth.mip};
                check(dev->CreateDepthStencilView(t->res.Get(), &x, v.GetAddressOf()), "a depth target");
            }
            ds = v.Get();
            w = std::max(1, t->d.w >> d.depth.mip); h = std::max(1, t->d.h >> d.depth.mip);
        }
        ctx->OMSetRenderTargets((UINT)d.color.size(), rt, ds);
        for (size_t i = 0; i < d.color.size(); i++) if (d.color[i].load == Load::Clear) ctx->ClearRenderTargetView(rt[i], d.color[i].clear);
        if (ds && d.depth.load == Load::Clear) ctx->ClearDepthStencilView(ds, D3D11_CLEAR_DEPTH, d.depth.clear[0], 0);
        viewport(0, 0, w, h);
        scissor(0, 0, w, h);
    }
    void viewport(int x, int y, int w, int h) override { const D3D11_VIEWPORT v = {(float)x, (float)y, (float)w, (float)h, 0, 1}; ctx->RSSetViewports(1, &v); }
    void scissor(int x, int y, int w, int h) override { const D3D11_RECT r = {std::max(0, x), std::max(0, y), std::max(0, x + w), std::max(0, y + h)}; ctx->RSSetScissorRects(1, &r); }
    void bind(Pipeline* pp) override {
        auto* p = (Pipe*)pp;
        ctx->VSSetShader(p->vs.Get(), nullptr, 0);
        ctx->PSSetShader(p->ps.Get(), nullptr, 0);
        ctx->IASetInputLayout(p->in.Get());
        ctx->IASetPrimitiveTopology(p->lines ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const float f[4] = {1, 1, 1, 1};
        ctx->OMSetBlendState(p->blend.Get(), f, 0xffffffff);
        ctx->OMSetDepthStencilState(p->depth.Get(), 0);
        ctx->RSSetState(p->raster.Get());
        if (!bound || bound->layout != p->layout) streamsDirty = true;
        bound = p;
    }
    void bind(Set* ss) override {
        auto* s = (SetX*)ss;
        const UINT at = s->slot ? PASS_VIEWS : 0;
        ctx->VSSetShaderResources(at, (UINT)s->v.size(), s->v.data());
        ctx->PSSetShaderResources(at, (UINT)s->v.size(), s->v.data());
    }
    void constants(int slot, const void* data, size_t size) override {
        D3D11_MAPPED_SUBRESOURCE m;
        D3D11_BUFFER_DESC d;
        consts[slot]->GetDesc(&d);
        if (size > d.ByteWidth) throw std::runtime_error("too many constants");
        check(ctx->Map(consts[slot].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "Map");
        memcpy(m.pData, data, size);
        ctx->Unmap(consts[slot].Get(), 0);
    }
    void vertices(Buffer* b, int s, size_t offset) override { stream[s] = (Buf*)b; streamAt[s] = offset; streamsDirty = true; }
    void indices(Buffer* b, bool wide, size_t offset) override { ctx->IASetIndexBuffer(((Buf*)b)->res.Get(), wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, (UINT)offset); }
    void flush() {
        if (!streamsDirty || !bound) return;
        streamsDirty = false;
        const UINT s = bound->layout == Layout::Flat ? 20 : bound->layout == Layout::Line ? 28 : 32, strides[2] = {s, s};
        ID3D11Buffer* b[2] = {};
        UINT at[2] = {};
        for (int i = 0; i < 2; i++) if (stream[i]) { b[i] = stream[i]->res.Get(); at[i] = (UINT)streamAt[i]; }
        ctx->IASetVertexBuffers(0, 2, b, strides, at);
    }
    void draw(int count, int first, int instances) override { flush(); ctx->DrawInstanced((UINT)count, (UINT)instances, (UINT)first, 0); }
    void drawIndexed(int count, int first, int base, int instances) override { flush(); ctx->DrawIndexedInstanced((UINT)count, (UINT)instances, (UINT)first, base, 0); }
    void endPass() override { stamp(); }
    void collect() {
        if (!info) return;
        const UINT64 n = info->GetNumStoredMessages();
        for (UINT64 i = 0; i < n && messages.size() < 200; i++) {
            SIZE_T size = 0;
            info->GetMessage(i, nullptr, &size);
            std::vector<char> m(size);
            if (SUCCEEDED(info->GetMessage(i, (D3D11_MESSAGE*)m.data(), &size))) messages.push_back(((D3D11_MESSAGE*)m.data())->pDescription);
        }
        info->ClearStoredMessages();
    }
    void end(bool vsync) override {
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        if (times_[turn].whole) ctx->End(times_[turn].whole.Get());
        turn = (turn + 1) % 4;
        if (swap && !aside) shown();
        if (swap && !aside) check(swap->Present(vsync ? 1 : 0, !vsync && tearing ? DXGI_PRESENT_ALLOW_TEARING : 0), "Present");
        else ctx->Flush();
        check(dev->GetDeviceRemovedReason(), "the graphics device");
        if (!aside) taken = false;
        frameNo++;
        trimSets();
        collect();
    }

    // ---- the queue in front of the screen
    HANDLE queueFree = nullptr;
    bool taken = false;                     // there is room for this picture, it was waited for
    int allowed = 0;
    std::chrono::steady_clock::time_point readyAt{};
    void ready() override {
        if (taken || !queueFree || !swap) return;
        const auto now = std::chrono::steady_clock::now();
        const double was = std::chrono::duration<double, std::milli>(now - readyAt).count();
        ComPtr<IDXGISwapChain2> s;
        const int want = queueLength(was);
        if (want != allowed && SUCCEEDED(swap.As(&s))) {
            // a shorter queue: the room that is gone has to be waited for once
            if (want < allowed) WaitForSingleObjectEx(queueFree, 100, FALSE);
            s->SetMaximumFrameLatency((UINT)want);
            allowed = want;
        }
        WaitForSingleObjectEx(queueFree, 200, FALSE);
        readyAt = std::chrono::steady_clock::now();
        taken = true;
    }
    void openQueue() {
        ComPtr<IDXGISwapChain2> s;
        if (queueFree || !queueFlag || FAILED(swap.As(&s))) return;
        s->SetMaximumFrameLatency(2);
        allowed = 2;
        queueFree = s->GetFrameLatencyWaitableObject();
    }
    void shown() { workMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - readyAt).count(); }
    bool queueFlag = true;

    // ---- window
    void makeSwapchain() {
        swapStale = false;
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        if (back) { forget(back, nullptr); delete back; back = nullptr; }
        ctx->Flush();
        if (window.w < 1 || window.h < 1) return;
        ComPtr<IDXGIFactory5> f5;
        BOOL can = FALSE;
        if (SUCCEEDED(factory.As(&f5)) && SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &can, sizeof can))) tearing = can;
        const UINT flags = (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0) | (queueFlag ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0);
        if (swap) check(swap->ResizeBuffers(2, (UINT)window.w, (UINT)window.h, DXGI_FORMAT_R8G8B8A8_UNORM, flags), "ResizeBuffers");
        else {
            DXGI_SWAP_CHAIN_DESC1 d = {};
            d.Width = (UINT)window.w; d.Height = (UINT)window.h; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Flags = flags;
            HRESULT r = factory->CreateSwapChainForHwnd(dev.Get(), (HWND)window.native, &d, nullptr, nullptr, swap.GetAddressOf());
            if (FAILED(r)) { d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; d.Flags = 0; tearing = queueFlag = false; r = factory->CreateSwapChainForHwnd(dev.Get(), (HWND)window.native, &d, nullptr, nullptr, swap.GetAddressOf()); }     // Windows 7 and 8
            check(r, "CreateSwapChainForHwnd");
            factory->MakeWindowAssociation((HWND)window.native, DXGI_MWA_NO_ALT_ENTER);
            openQueue();
            if (ComPtr<IDXGIDevice1> one; !queueFlag && SUCCEEDED(dev.As(&one))) one->SetMaximumFrameLatency(1);
        }
        back = new Tex;
        check(swap->GetBuffer(0, IID_PPV_ARGS(back->res.GetAddressOf())), "GetBuffer");
        back->d = {window.w, window.h, Format::RGBA8, 1, 1, TARGET, false, "window"};
        back->id = nextId++;
    }
    Texture* backbuffer() override { return back; }
    void resize(int w, int h) override { if (w != window.w || h != window.h) { window.w = w; window.h = h; swapStale = true; } }
    void wait() override {
        const D3D11_QUERY_DESC q = {D3D11_QUERY_EVENT, 0};
        ComPtr<ID3D11Query> e;
        if (FAILED(dev->CreateQuery(&q, e.GetAddressOf()))) return;
        ctx->End(e.Get());
        BOOL done = FALSE;
        while (ctx->GetData(e.Get(), &done, sizeof done, 0) == S_FALSE) Sleep(0);
    }
    bool read(Texture* tt, std::vector<uint8_t>& out) override {
        auto* t = (Tex*)tt;
        D3D11_TEXTURE2D_DESC d;
        t->res->GetDesc(&d);
        d.MipLevels = d.ArraySize = 1; d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> s;
        check(dev->CreateTexture2D(&d, nullptr, s.GetAddressOf()), "a texture to read");
        ctx->CopySubresourceRegion(s.Get(), 0, 0, 0, 0, t->res.Get(), 0, nullptr);
        D3D11_MAPPED_SUBRESOURCE m;
        check(ctx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m), "Map");
        const size_t row = (size_t)t->d.w * formatInfo(t->d.format).bytes;
        out.resize(row * (size_t)t->d.h);
        for (int y = 0; y < t->d.h; y++) memcpy(&out[(size_t)y * row], (char*)m.pData + (size_t)y * m.RowPitch, row);
        ctx->Unmap(s.Get(), 0);
        return true;
    }

    ~D3D11Device() override {
        if (ctx) { ctx->ClearState(); ctx->Flush(); }
        for (auto& s : sets) delete (SetX*)s.second;
        delete back;
        for (Tex* t : textures) delete t;
        for (Buf* b : buffers) delete b;
    }
};

}  // namespace

std::unique_ptr<Device> createD3D11(const Options& o, std::string& error) {
    try { return std::make_unique<D3D11Device>(o); }
    catch (const std::exception& e) { error = e.what(); return nullptr; }
}

}  // namespace vxe::gpu
#endif

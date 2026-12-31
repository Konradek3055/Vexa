// Direct3D 12. d3d12.dll and dxgi.dll are loaded when needed, so the program starts on a PC without them too.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <chrono>
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <stdexcept>

#include "between_d3d12.h"
#include "gpu.h"
#include "upscale_d3d12.h"

namespace vxe::gpu {

namespace {

using Microsoft::WRL::ComPtr;
typedef HRESULT(WINAPI* SerializeRoot)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
constexpr int FRAMES = 2, QUERIES = 512, BACK = 3;
constexpr uint32_t HEAP = 200000;
const auto READ = (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
const auto DEPTH_READ = (D3D12_RESOURCE_STATES)(READ | D3D12_RESOURCE_STATE_DEPTH_READ);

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
        case Format::D32F: return DXGI_FORMAT_D32_FLOAT;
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
    ComPtr<ID3D12Resource> res;
    std::vector<D3D12_RESOURCE_STATES> state;                   // of every mip of every layer
    std::map<uint32_t, uint32_t> targets;                       // mip, layer, read-only → place in the heap of targets
    bool window = false;
};
struct Buf : Buffer { ComPtr<ID3D12Resource> res; D3D12_GPU_VIRTUAL_ADDRESS at = 0; ID3D12Resource* in = nullptr; uint64_t offset = 0; bool filled = false; };
struct Shape : RayShape { ComPtr<ID3D12Resource> res; };
struct RayRoom { ComPtr<ID3D12Resource> res, scratch; uint64_t size = 0, scratchSize = 0; };
struct Pipe : Pipeline { ComPtr<ID3D12PipelineState> p; bool lines = false; int strides = 0; Layout layout = Layout::None; };
struct SetX : Set { uint32_t first = 0; int count = 0; };

struct Chunk { ComPtr<ID3D12Resource> res; char* ptr = nullptr; D3D12_GPU_VIRTUAL_ADDRESS at = 0; uint64_t size = 0, used = 0; };
struct Frame {
    ComPtr<ID3D12CommandAllocator> alloc, upAlloc;
    ComPtr<ID3D12GraphicsCommandList> cmd, up;
    bool uploading = false;
    uint64_t fence = 0;
    std::vector<Chunk> chunks;
    size_t chunk = 0;
    std::vector<std::function<void()>> trash;
    std::vector<std::string> names;
    std::vector<RayRoom> rays;
    size_t raysUsed = 0;
};

class D3D12Device : public Device {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> dev;
    ComPtr<ID3D12Device5> dev5;
    D3D12_GPU_VIRTUAL_ADDRESS rayAt[3] = {};                // the scene of the rays and its two buffers, for the passes that follow
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12DescriptorHeap> heap, rtvHeap, dsvHeap;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12InfoQueue> info;
    ComPtr<ID3D12QueryHeap> queries;
    ComPtr<ID3D12Resource> queryData;
    ComPtr<IDXGISwapChain3> swap;
    HANDLE event = nullptr;
    uint32_t step = 0, rtvStep = 0, dsvStep = 0, heapUsed = 0, rtvUsed = 0, dsvUsed = 0;
    std::vector<uint32_t> freeSets[2], freeRtv, freeDsv;
    Frame frames[FRAMES];
    int cur = 0, queryCount = 0;
    uint64_t fenceNo = 0, frequency = 1;
    bool tearing = false, recording = false;
    Window window;
    bool swapStale = false;
    Tex* back[BACK] = {};
    std::vector<Tex*> textures;
    std::vector<Buf*> buffers;
    const Pipe* bound = nullptr;
    Buf* stream[2] = {};
    size_t streamAt[2] = {};
    bool streamsDirty = false;
    D3D12_GPU_VIRTUAL_ADDRESS constantsAt[3] = {};
    std::unique_ptr<Upscalers12> scalers;
    Upscalers12& upscalers() { if (!scalers) scalers = std::make_unique<Upscalers12>(dev.Get(), [this](std::string s) { if (messages.size() < 200) messages.push_back(std::move(s)); }); return *scalers; }

public:
    Api api() const override { return Api::D3D12; }

    explicit D3D12Device(const Options& o) : window(o.window) {
        HMODULE d12 = LoadLibraryA("d3d12.dll"), dx = LoadLibraryA("dxgi.dll");
        if (!d12 || !dx) throw std::runtime_error("Direct3D 12 is not installed");
        auto makeDevice = (PFN_D3D12_CREATE_DEVICE)(void*)GetProcAddress(d12, "D3D12CreateDevice");
        auto makeRoot = (SerializeRoot)(void*)GetProcAddress(d12, "D3D12SerializeRootSignature");
        auto getDebug = (PFN_D3D12_GET_DEBUG_INTERFACE)(void*)GetProcAddress(d12, "D3D12GetDebugInterface");
        typedef HRESULT(WINAPI * MakeFactory)(UINT, REFIID, void**);
        auto makeFactory = (MakeFactory)(void*)GetProcAddress(dx, "CreateDXGIFactory2");
        if (!makeDevice || !makeRoot || !makeFactory) throw std::runtime_error("this Windows has no Direct3D 12");
        if (o.debug) {
            ComPtr<ID3D12Debug> dbg;
            if (getDebug && SUCCEEDED(getDebug(IID_PPV_ARGS(dbg.GetAddressOf())))) dbg->EnableDebugLayer();
        }
        check(makeFactory(0, IID_PPV_ARGS(factory.GetAddressOf())), "CreateDXGIFactory2");
        auto fits = [&](IDXGIAdapter1* a) { return SUCCEEDED(makeDevice(a, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr)); };
        if (o.software) factory->EnumWarpAdapter(IID_PPV_ARGS(adapter.GetAddressOf()));
        else {
            ComPtr<IDXGIFactory6> f6;
            factory.As(&f6);
            for (UINT i = 0; !adapter; i++) {
                ComPtr<IDXGIAdapter1> a;
                if (FAILED(f6 ? f6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(a.GetAddressOf())) : factory->EnumAdapters1(i, a.GetAddressOf()))) break;
                DXGI_ADAPTER_DESC1 d;
                a->GetDesc1(&d);
                if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && fits(a.Get())) adapter = a;
            }
        }
        if (!adapter) throw std::runtime_error("no graphics card with Direct3D 12");
        check(makeDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(dev.GetAddressOf())), "D3D12CreateDevice");
        DXGI_ADAPTER_DESC1 ad;
        adapter->GetDesc1(&ad);
        char name[256];
        WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, sizeof name, nullptr, nullptr);
        name[255] = 0;
        cap.device = name;
        cap.software = o.software || (ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
        cap.bc = true;
        cap.maxTexture = 16384;
        cap.memory = ad.DedicatedVideoMemory ? ad.DedicatedVideoMemory : ad.SharedSystemMemory / 2;
        cap.maxAnisotropy = 16;
        for (const DXGI_FORMAT s : {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_D32_FLOAT}) {
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q = {s, 8, D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE, 0};
            const bool eight = SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &q, sizeof q)) && q.NumQualityLevels > 0;
            cap.maxSamples = eight && (s == DXGI_FORMAT_R16G16B16A16_FLOAT || cap.maxSamples == 8) ? 8 : 4;
        }
        D3D12_FEATURE_DATA_SHADER_MODEL sm = {D3D_SHADER_MODEL_6_0};
        if (FAILED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) || sm.HighestShaderModel < D3D_SHADER_MODEL_6_0) throw std::runtime_error("the driver has no shader model 6");
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5 = {};
        if (SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &o5, sizeof o5))) cap.rayQuery = (int)o5.RaytracingTier >= 11;
        if (cap.rayQuery) {
            sm = {(D3D_SHADER_MODEL)0x65};
            cap.rayQuery = SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) && (int)sm.HighestShaderModel >= 0x65 && SUCCEEDED(dev.As(&dev5));
        }
        if (o.debug) {
            dev.As(&info);
            if (info) {
                // a clear colour other than the one given at creation is slower, not wrong
                D3D12_MESSAGE_ID quiet[] = {D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE, D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE};
                D3D12_MESSAGE_SEVERITY low[] = {D3D12_MESSAGE_SEVERITY_INFO};
                D3D12_INFO_QUEUE_FILTER f = {};
                f.DenyList.NumIDs = 2; f.DenyList.pIDList = quiet; f.DenyList.NumSeverities = 1; f.DenyList.pSeverityList = low;
                info->PushStorageFilter(&f);
            } else messages.push_back("the Direct3D 12 debug layer is not installed");
        }
        D3D12_COMMAND_QUEUE_DESC qd = {};
        check(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(queue.GetAddressOf())), "CreateCommandQueue");
        queue->GetTimestampFrequency(&frequency);
        check(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())), "CreateFence");
        event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        auto makeHeap = [&](D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool visible, ComPtr<ID3D12DescriptorHeap>& h) {
            D3D12_DESCRIPTOR_HEAP_DESC d = {t, n, visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
            check(dev->CreateDescriptorHeap(&d, IID_PPV_ARGS(h.GetAddressOf())), "CreateDescriptorHeap");
            return dev->GetDescriptorHandleIncrementSize(t);
        };
        step = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, HEAP, true, heap);
        rtvStep = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4096, false, rtvHeap);
        dsvStep = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1024, false, dsvHeap);
        for (Frame& f : frames) {
            for (int up = 0; up < 2; up++) check(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS((up ? f.upAlloc : f.alloc).GetAddressOf())), "CreateCommandAllocator");
            check(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, f.alloc.Get(), nullptr, IID_PPV_ARGS(f.cmd.GetAddressOf())), "CreateCommandList");
            check(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, f.upAlloc.Get(), nullptr, IID_PPV_ARGS(f.up.GetAddressOf())), "CreateCommandList");
            f.cmd->Close();
            f.up->Close();
        }
        makeRootSignature(makeRoot);
        D3D12_QUERY_HEAP_DESC qh = {D3D12_QUERY_HEAP_TYPE_TIMESTAMP, QUERIES * FRAMES, 0};
        if (SUCCEEDED(dev->CreateQueryHeap(&qh, IID_PPV_ARGS(queries.GetAddressOf())))) queryData = rawBuffer(QUERIES * FRAMES * 8, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        const uint32_t px = 0xffffffff;
        dummy = texture({1, 1, Format::RGBA8, 1, 1, SAMPLED, false, "white"}, &px);
        if (window.native) makeSwapchain();
    }

    void makeRootSignature(SerializeRoot serialize) {
        D3D12_DESCRIPTOR_RANGE r[2] = {};
        r[0] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, PASS_VIEWS, 0, 1, 0};
        r[1] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, MAT_VIEWS, 16, 2, 0};
        D3D12_ROOT_PARAMETER p[8] = {};
        for (int i = 0; i < 3; i++) { p[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[i].Descriptor.ShaderRegister = (UINT)i; }
        for (int i = 0; i < 2; i++) { p[3 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3 + i].DescriptorTable = {1, &r[i]}; }
        for (int i = 0; i < 3; i++) { p[5 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; p[5 + i].Descriptor.ShaderRegister = (UINT)i; p[5 + i].Descriptor.RegisterSpace = 3; p[5 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_STATIC_SAMPLER_DESC s[6] = {};
        for (int i = 0; i < 6; i++) {
            s[i].ShaderRegister = (UINT)i;
            s[i].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            s[i].AddressU = s[i].AddressV = s[i].AddressW = i == 0 || i == 5 ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : i == 4 ? D3D12_TEXTURE_ADDRESS_MODE_BORDER : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            s[i].MaxLOD = D3D12_FLOAT32_MAX;
            s[i].BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
            s[i].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            s[i].MaxAnisotropy = 1;
        }
        s[0].Filter = D3D12_FILTER_ANISOTROPIC;
        s[0].MaxAnisotropy = 16;
        s[2].Filter = s[5].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
        s[3].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        s[3].ComparisonFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        D3D12_ROOT_SIGNATURE_DESC d = {cap.rayQuery ? 8u : 5u, p, 6, s, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> code, err;
        check(serialize(&d, D3D_ROOT_SIGNATURE_VERSION_1, code.GetAddressOf(), err.GetAddressOf()), "D3D12SerializeRootSignature");
        check(dev->CreateRootSignature(0, code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(root.GetAddressOf())), "CreateRootSignature");
    }

    // ---- memory
    ComPtr<ID3D12Resource> rawBuffer(uint64_t size, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state, bool writable = false) {
        D3D12_HEAP_PROPERTIES hp = {};
        hp.Type = type;
        D3D12_RESOURCE_DESC d = {};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (writable) d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        ComPtr<ID3D12Resource> r;
        check(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(r.GetAddressOf())), "a buffer");
        return r;
    }
    /** Room in memory that the CPU writes and the GPU reads in this frame. */
    Chunk& room(uint64_t size, uint64_t align, uint64_t& at) {
        Frame& f = frames[cur];
        for (;; f.chunk++) {
            if (f.chunk == f.chunks.size()) {
                Chunk c;
                c.size = std::max<uint64_t>(4 << 20, size + align);
                c.res = rawBuffer(c.size, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
                D3D12_RANGE none = {0, 0};
                check(c.res->Map(0, &none, (void**)&c.ptr), "Map");
                c.at = c.res->GetGPUVirtualAddress();
                f.chunks.push_back(c);
            }
            Chunk& c = f.chunks[f.chunk];
            at = (c.used + align - 1) / align * align;
            if (at + size <= c.size) { c.used = at + size; return c; }
        }
    }
    ID3D12GraphicsCommandList* uploads() {
        Frame& f = frames[cur];
        if (!f.uploading) { f.upAlloc->Reset(); check(f.up->Reset(f.upAlloc.Get(), nullptr), "Reset"); f.uploading = true; }
        return f.up.Get();
    }

    // ---- resources
    static uint32_t sub(const Tex* t, int mip, int layer) { return (uint32_t)(mip + layer * t->d.mips); }
    void barrier(ID3D12GraphicsCommandList* c, Tex* t, int mip, int mips, int layer, int layers, D3D12_RESOURCE_STATES to) {
        std::vector<D3D12_RESOURCE_BARRIER> b;
        for (int l = layer; l < layer + layers; l++) for (int m = mip; m < mip + mips; m++) {
            D3D12_RESOURCE_STATES& s = t->state[sub(t, m, l)];
            if (s == to || (to == READ && s == DEPTH_READ)) continue;
            D3D12_RESOURCE_BARRIER x = {};
            x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            x.Transition = {t->res.Get(), sub(t, m, l), s, to};
            b.push_back(x);
            s = to;
        }
        if (!b.empty()) c->ResourceBarrier((UINT)b.size(), b.data());
    }
    void upload(Tex* t, int mip, int layer, int x, int y, int w, int h, const char* data) {
        const FormatInfo fi = formatInfo(t->d.format);
        const uint32_t across = (uint32_t)((w + fi.block - 1) / fi.block), down = (uint32_t)((h + fi.block - 1) / fi.block), row = across * fi.bytes, pitch = (row + 255) & ~255u;
        uint64_t at;
        ID3D12GraphicsCommandList* c = uploads();
        Chunk& r = room((uint64_t)pitch * down, 512, at);
        for (uint32_t i = 0; i < down; i++) memcpy(r.ptr + at + (uint64_t)i * pitch, data + (size_t)i * row, row);
        D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
        dst.pResource = t->res.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = sub(t, mip, layer);
        src.pResource = r.res.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = {at, {dxgi(t->d.format), across * fi.block, down * fi.block, 1, pitch}};
        barrier(c, t, mip, 1, layer, 1, D3D12_RESOURCE_STATE_COPY_DEST);
        c->CopyTextureRegion(&dst, (UINT)x, (UINT)y, 0, &src, nullptr);
    }
    Texture* texture(const TexDesc& d, const void* data) override {
        auto t = std::make_unique<Tex>();
        t->d = d;
        t->id = nextId++;
        D3D12_HEAP_PROPERTIES hp = {};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC r = {};
        r.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        r.Width = (UINT64)d.w; r.Height = (UINT)d.h; r.DepthOrArraySize = (UINT16)d.layers; r.MipLevels = (UINT16)d.mips; r.SampleDesc.Count = (UINT)d.samples;
        r.Format = d.format == Format::D32F ? DXGI_FORMAT_R32_TYPELESS : dxgi(d.format);
        if (r.Format == DXGI_FORMAT_UNKNOWN) throw std::runtime_error("this texture format does not exist in Direct3D");
        if (d.use & TARGET) r.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (d.use & WRITTEN) r.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if (d.use & DEPTH) r.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE cv = {};
        cv.Format = dxgi(d.format);
        const D3D12_RESOURCE_STATES first = data ? D3D12_RESOURCE_STATE_COPY_DEST : d.use & DEPTH ? D3D12_RESOURCE_STATE_DEPTH_WRITE : d.use & TARGET ? D3D12_RESOURCE_STATE_RENDER_TARGET : READ;
        check(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, first, d.use & (TARGET | DEPTH) ? &cv : nullptr, IID_PPV_ARGS(t->res.GetAddressOf())), "a texture");
        t->state.assign((size_t)(d.mips * d.layers), first);
        if (data) {
            const char* p = (const char*)data;
            const FormatInfo fi = formatInfo(d.format);
            for (int l = 0; l < d.layers; l++) for (int m = 0; m < d.mips; m++) {
                const int w = std::max(1, d.w >> m), h = std::max(1, d.h >> m);
                upload(t.get(), m, l, 0, 0, w, h, p);
                p += (size_t)((w + fi.block - 1) / fi.block) * (size_t)((h + fi.block - 1) / fi.block) * fi.bytes;
            }
            barrier(uploads(), t.get(), 0, d.mips, 0, d.layers, READ);
        }
        textures.push_back(t.get());
        return t.release();
    }
    void update(Texture* t, int mip, int layer, int x, int y, int w, int h, const void* data) override {
        upload((Tex*)t, mip, layer, x, y, w, h, (const char*)data);
        barrier(uploads(), (Tex*)t, mip, 1, layer, 1, READ);
    }
    Buffer* buffer(BufUse use, size_t size, uint32_t stride, const void* data, bool dynamic) override {
        auto b = std::make_unique<Buf>();
        b->size = size; b->stride = stride; b->use = use; b->dynamic = dynamic; b->id = nextId++;
        if (!dynamic) {
            b->res = rawBuffer(size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON);
            b->in = b->res.Get();
            b->at = b->res->GetGPUVirtualAddress();
            if (data) {
                uint64_t at;
                ID3D12GraphicsCommandList* c = uploads();
                Chunk& r = room(size, 16, at);
                memcpy(r.ptr + at, data, size);
                c->CopyBufferRegion(b->in, 0, r.res.Get(), at, size);
                D3D12_RESOURCE_BARRIER x = {};
                x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                x.Transition = {b->in, 0, D3D12_RESOURCE_STATE_COPY_DEST, use == BufUse::Storage ? READ : (D3D12_RESOURCE_STATES)((use == BufUse::Index ? D3D12_RESOURCE_STATE_INDEX_BUFFER : D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) | (cap.rayQuery ? D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE : 0))};
                c->ResourceBarrier(1, &x);
                b->filled = true;
            }
        } else if (data) update(b.get(), data, size);
        buffers.push_back(b.get());
        return b.release();
    }
    void update(Buffer* bb, const void* data, size_t size) override {
        auto* b = (Buf*)bb;
        uint64_t at;
        uint64_t align = b->use == BufUse::Storage ? b->stride : 16;
        while (align % 16) align *= 2;
        Chunk& c = room(std::max(size, (size_t)b->size), align, at);
        memcpy(c.ptr + at, data, size);
        b->in = c.res.Get(); b->at = c.at + at; b->offset = at;
        b->version++;
    }
    void fill(Buffer* bb, size_t to, const void* data, size_t size) override {
        auto* b = (Buf*)bb;
        if (b->dynamic || to + size > b->size) throw std::runtime_error("fill() outside of a buffer");
        if (!size) return;
        const D3D12_RESOURCE_STATES seen = b->use == BufUse::Storage ? READ : (D3D12_RESOURCE_STATES)((b->use == BufUse::Index ? D3D12_RESOURCE_STATE_INDEX_BUFFER : D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) | (cap.rayQuery ? D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE : 0));
        uint64_t at;
        ID3D12GraphicsCommandList* c = uploads();
        Chunk& r = room(size, 16, at);
        memcpy(r.ptr + at, data, size);
        D3D12_RESOURCE_BARRIER x = {};
        x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        x.Transition = {b->in, 0, seen, D3D12_RESOURCE_STATE_COPY_DEST};
        if (b->filled) c->ResourceBarrier(1, &x);
        c->CopyBufferRegion(b->in, to, r.res.Get(), at, size);
        x.Transition = {b->in, 0, D3D12_RESOURCE_STATE_COPY_DEST, seen};
        c->ResourceBarrier(1, &x);
        b->filled = true;
    }
    // ---- rays
    void built(ID3D12GraphicsCommandList* c, ID3D12Resource* r) { D3D12_RESOURCE_BARRIER x = {}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; x.UAV.pResource = r; c->ResourceBarrier(1, &x); }
    void build(const D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS& in, ID3D12Resource* to, ID3D12Resource* scratch) {
        ComPtr<ID3D12GraphicsCommandList4> c4;
        check(frames[cur].up.As(&c4), "ID3D12GraphicsCommandList4");
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC d = {};
        d.DestAccelerationStructureData = to->GetGPUVirtualAddress();
        d.Inputs = in;
        d.ScratchAccelerationStructureData = scratch->GetGPUVirtualAddress();
        c4->BuildRaytracingAccelerationStructure(&d, 0, nullptr);
        built(frames[cur].up.Get(), to);
    }
    RayShape* rayShape(Buffer* vb, int count, Buffer* ib, int indices) override {
        if (!cap.rayQuery || !vb || !ib || indices < 3 || vb->dynamic) return nullptr;
        D3D12_RAYTRACING_GEOMETRY_DESC g = {};
        g.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        g.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
        g.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
        g.Triangles.IndexCount = (UINT)indices;
        g.Triangles.VertexCount = (UINT)count;
        g.Triangles.IndexBuffer = ((Buf*)ib)->at;
        g.Triangles.VertexBuffer.StartAddress = ((Buf*)vb)->at;
        g.Triangles.VertexBuffer.StrideInBytes = vb->stride;
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in = {};
        in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        in.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        in.NumDescs = 1;
        in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
        in.pGeometryDescs = &g;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sz = {};
        dev5->GetRaytracingAccelerationStructurePrebuildInfo(&in, &sz);
        auto s = std::make_unique<Shape>();
        s->res = rawBuffer(sz.ResultDataMaxSizeInBytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, true);
        ComPtr<ID3D12Resource> scratch = rawBuffer(sz.ScratchDataSizeInBytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, true);
        uploads();
        build(in, s->res.Get(), scratch.Get());
        later([scratch] {});
        return s.release();
    }
    void destroy(RayShape* r) override { if (r) later([s = (Shape*)r] { delete s; }); }
    void rayScene(const std::vector<RayThing>& things, Buffer* t1, Buffer* t2) override {
        if (!cap.rayQuery) return;
        std::vector<D3D12_RAYTRACING_INSTANCE_DESC> all;
        all.reserve(things.size());
        for (const RayThing& t : things) {
            if (!t.shape) continue;
            D3D12_RAYTRACING_INSTANCE_DESC i = {};
            memcpy(i.Transform, t.row, 48);
            i.InstanceID = t.id & 0xFFFFFF;
            i.InstanceMask = t.mask;
            i.Flags = D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE | (t.opaque ? D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_OPAQUE : D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_NON_OPAQUE);
            i.AccelerationStructure = ((Shape*)t.shape)->res->GetGPUVirtualAddress();
            all.push_back(i);
        }
        uploads();
        uint64_t at;
        Chunk& c = room(std::max<size_t>(1, all.size()) * sizeof(D3D12_RAYTRACING_INSTANCE_DESC), D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT, at);
        if (!all.empty()) memcpy(c.ptr + at, all.data(), all.size() * sizeof all[0]);
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in = {};
        in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        in.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        in.NumDescs = (UINT)all.size();
        in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
        in.InstanceDescs = c.at + at;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sz = {};
        dev5->GetRaytracingAccelerationStructurePrebuildInfo(&in, &sz);
        Frame& f = frames[cur];
        if (f.raysUsed == f.rays.size()) f.rays.emplace_back();
        RayRoom& r = f.rays[f.raysUsed++];                                      // the card is done with the last use of this one
        if (r.size < sz.ResultDataMaxSizeInBytes || r.scratchSize < sz.ScratchDataSizeInBytes) {
            r.size = sz.ResultDataMaxSizeInBytes * 3 / 2;
            r.scratchSize = sz.ScratchDataSizeInBytes * 3 / 2;
            r.res = rawBuffer(r.size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, true);
            r.scratch = rawBuffer(r.scratchSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, true);
        }
        build(in, r.res.Get(), r.scratch.Get());
        rayAt[0] = r.res->GetGPUVirtualAddress();
        rayAt[1] = ((Buf*)t1)->at;
        rayAt[2] = ((Buf*)t2)->at;
    }

    void later(std::function<void()> f) { frames[cur].trash.push_back(std::move(f)); }
    void destroy(Texture* tt) override {
        if (!tt) return;
        auto* t = (Tex*)tt;
        forget(t, nullptr);
        if (scalers && (t->d.use & WRITTEN)) scalers->forget(t->id, [this](std::function<void()> fn) { later(std::move(fn)); });
        textures.erase(std::remove(textures.begin(), textures.end(), t), textures.end());
        later([this, t] { freeTargets(t); delete t; });
    }
    void destroy(Buffer* bb) override {
        if (!bb) return;
        auto* b = (Buf*)bb;
        forget(nullptr, b);
        buffers.erase(std::remove(buffers.begin(), buffers.end(), b), buffers.end());
        for (auto& s : stream) if (s == b) s = nullptr;
        later([b] { delete b; });
    }
    void freeTargets(Tex* t) {
        for (auto& x : t->targets) (t->d.format == Format::D32F ? freeDsv : freeRtv).push_back(x.second);
        t->targets.clear();
    }
    D3D12_CPU_DESCRIPTOR_HANDLE target(Tex* t, int mip, int layer, bool readOnly) {
        const bool depth = t->d.format == Format::D32F;
        const uint32_t k = (uint32_t)mip | (uint32_t)layer << 8 | (uint32_t)readOnly << 24;
        auto it = t->targets.find(k);
        auto place = [&](uint32_t i) { D3D12_CPU_DESCRIPTOR_HANDLE h = (depth ? dsvHeap : rtvHeap)->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)i * (depth ? dsvStep : rtvStep); return h; };
        if (it != t->targets.end()) return place(it->second);
        auto& list = depth ? freeDsv : freeRtv;
        uint32_t i;
        if (!list.empty()) { i = list.back(); list.pop_back(); } else i = depth ? dsvUsed++ : rtvUsed++;
        if (i >= (depth ? 1024u : 4096u)) throw std::runtime_error("too many render targets");
        const bool array = t->d.layers > 1;
        if (depth) {
            D3D12_DEPTH_STENCIL_VIEW_DESC d = {};
            d.Format = DXGI_FORMAT_D32_FLOAT;
            d.Flags = readOnly ? D3D12_DSV_FLAG_READ_ONLY_DEPTH : D3D12_DSV_FLAG_NONE;
            d.ViewDimension = array ? D3D12_DSV_DIMENSION_TEXTURE2DARRAY : t->d.samples > 1 ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
            if (array) d.Texture2DArray = {(UINT)mip, (UINT)layer, 1}; else if (t->d.samples == 1) d.Texture2D = {(UINT)mip};
            dev->CreateDepthStencilView(t->res.Get(), &d, place(i));
        } else {
            D3D12_RENDER_TARGET_VIEW_DESC d = {};
            d.Format = dxgi(t->d.format);
            d.ViewDimension = array ? D3D12_RTV_DIMENSION_TEXTURE2DARRAY : t->d.samples > 1 ? D3D12_RTV_DIMENSION_TEXTURE2DMS : D3D12_RTV_DIMENSION_TEXTURE2D;
            if (array) d.Texture2DArray = {(UINT)mip, (UINT)layer, 1, 0}; else if (t->d.samples == 1) d.Texture2D = {(UINT)mip, 0};
            dev->CreateRenderTargetView(t->res.Get(), &d, place(i));
        }
        t->targets[k] = i;
        return place(i);
    }

    // ---- sets
    Set* makeSet(int slot, const std::vector<View>& views) override {
        auto s = std::make_unique<SetX>();
        s->count = slot ? MAT_VIEWS : PASS_VIEWS;
        if (!freeSets[slot].empty()) { s->first = freeSets[slot].back(); freeSets[slot].pop_back(); }
        else { if (heapUsed + (uint32_t)s->count > HEAP) throw std::runtime_error("too many sets of textures"); s->first = heapUsed; heapUsed += (uint32_t)s->count; }
        for (int i = 0; i < s->count; i++) {
            const View v = i < (int)views.size() ? views[(size_t)i] : View();
            D3D12_CPU_DESCRIPTOR_HANDLE h = heap->GetCPUDescriptorHandleForHeapStart();
            h.ptr += (SIZE_T)(s->first + (uint32_t)i) * step;
            D3D12_SHADER_RESOURCE_VIEW_DESC d = {};
            d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            if (slot == 0 && i >= PASS_TEX) {
                auto* b = (Buf*)v.buf;
                d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
                d.Buffer.StructureByteStride = b && b->in ? b->stride : 16;
                d.Buffer.NumElements = b && b->in ? (UINT)(b->size / b->stride) : 1;
                d.Buffer.FirstElement = b && b->in && b->dynamic ? b->offset / b->stride : 0;
                dev->CreateShaderResourceView(b ? b->in : nullptr, &d, h);
                continue;
            }
            auto* t = (Tex*)(v.tex ? v.tex : dummy);
            const UINT from = v.mip >= 0 ? (UINT)v.mip : 0, count = v.mip >= 0 ? 1 : (UINT)t->d.mips;
            d.Format = t->d.format == Format::D32F ? DXGI_FORMAT_R32_FLOAT : dxgi(t->d.format);
            if (t->d.cube && v.layer < 0) { d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE; d.TextureCube = {from, count, 0}; }
            else if (t->d.layers > 1) { d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {from, count, v.layer >= 0 ? (UINT)v.layer : 0, v.layer >= 0 ? 1 : (UINT)t->d.layers, 0, 0}; }
            else if (t->d.samples > 1) d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMS;
            else { d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; d.Texture2D = {from, count, 0, 0}; }
            dev->CreateShaderResourceView(t->res.Get(), &d, h);
        }
        return s.release();
    }
    void dropSet(Set* ss) override {
        auto* s = (SetX*)ss;
        later([this, s] { freeSets[s->slot].push_back(s->first); delete s; });
    }

    std::unique_ptr<Pipeline> build(const PipeDesc& d) override {
        const ShaderCode *vs = findShader(d.vs), *ps = *d.ps ? findShader(d.ps) : nullptr;
        if (!vs || (*d.ps && !ps)) throw std::runtime_error(std::string("no shader ") + (vs ? d.ps : d.vs));
        D3D12_GRAPHICS_PIPELINE_STATE_DESC c = {};
        c.pRootSignature = root.Get();
        c.VS = {vs->dxil, vs->dxilSize};
        if (ps) c.PS = {ps->dxil, ps->dxilSize};
        for (int i = 0; i < 8; i++) {
            auto& b = c.BlendState.RenderTarget[i];
            b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            b.BlendEnable = d.blend != Blend::Off;
            const bool keep = d.blend == Blend::KeepAlpha || d.blend == Blend::KeepPremultiplied;
            b.SrcBlend = d.blend == Blend::Alpha || d.blend == Blend::KeepAlpha ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_ONE;
            b.DestBlend = d.blend == Blend::Add ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
            b.SrcBlendAlpha = keep ? D3D12_BLEND_ZERO : D3D12_BLEND_ONE;
            b.DestBlendAlpha = keep ? D3D12_BLEND_ONE : b.DestBlend;
            b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
            b.LogicOp = D3D12_LOGIC_OP_NOOP;
        }
        c.SampleMask = UINT_MAX;
        c.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        c.RasterizerState.CullMode = d.cull == Cull::Back ? D3D12_CULL_MODE_BACK : d.cull == Cull::Front ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
        c.RasterizerState.FrontCounterClockwise = TRUE;
        c.RasterizerState.DepthBias = (INT)d.bias;
        c.RasterizerState.SlopeScaledDepthBias = d.slopeBias;
        c.RasterizerState.DepthClipEnable = !d.clampDepth;
        c.DepthStencilState.DepthEnable = d.depth != Format::None && (d.cmp != Cmp::Always || d.depthWrite);
        c.DepthStencilState.DepthWriteMask = d.depthWrite ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        const D3D12_COMPARISON_FUNC cmp[] = {D3D12_COMPARISON_FUNC_ALWAYS, D3D12_COMPARISON_FUNC_GREATER, D3D12_COMPARISON_FUNC_GREATER_EQUAL, D3D12_COMPARISON_FUNC_EQUAL, D3D12_COMPARISON_FUNC_LESS, D3D12_COMPARISON_FUNC_LESS_EQUAL};
        c.DepthStencilState.DepthFunc = cmp[(int)d.cmp];
        const D3D12_DEPTH_STENCILOP_DESC so = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
        c.DepthStencilState.FrontFace = c.DepthStencilState.BackFace = so;
        auto el = [](const char* n, DXGI_FORMAT f, UINT s, UINT at) { return D3D12_INPUT_ELEMENT_DESC{n, 0, f, s, at, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}; };
        std::vector<D3D12_INPUT_ELEMENT_DESC> in;
        const DXGI_FORMAT F2 = DXGI_FORMAT_R32G32_FLOAT, F3 = DXGI_FORMAT_R32G32B32_FLOAT, F4 = DXGI_FORMAT_R32G32B32A32_FLOAT;
        if (d.layout == Layout::Mesh || d.layout == Layout::MeshSkin) in = {el("POSITION", F3, 0, 0), el("NORMAL", F3, 0, 12), el("TEXCOORD", F2, 0, 24)};
        if (d.layout == Layout::MeshSkin) { in.push_back(el("BLENDINDICES", F4, 1, 0)); in.push_back(el("BLENDWEIGHT", F4, 1, 16)); }
        if (d.layout == Layout::Flat) in = {el("POSITION", F2, 0, 0), el("TEXCOORD", F2, 0, 8), el("COLOR", DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16)};
        if (d.layout == Layout::Line) in = {el("POSITION", F3, 0, 0), el("COLOR", F4, 0, 12)};
        c.InputLayout = {in.data(), (UINT)in.size()};
        c.PrimitiveTopologyType = d.topology == Topology::Lines ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        c.NumRenderTargets = (UINT)d.color.size();
        for (size_t i = 0; i < d.color.size(); i++) c.RTVFormats[i] = dxgi(d.color[i]);
        c.DSVFormat = d.depth == Format::None ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_D32_FLOAT;
        c.SampleDesc.Count = (UINT)d.samples;
        c.RasterizerState.MultisampleEnable = d.samples > 1;
        auto p = std::make_unique<Pipe>();
        const HRESULT r = dev->CreateGraphicsPipelineState(&c, IID_PPV_ARGS(p->p.GetAddressOf()));
        if (FAILED(r)) collect();
        check(r, (std::string("the pipeline ") + d.vs + " " + d.ps).c_str());
        p->lines = d.topology == Topology::Lines;
        p->layout = d.layout;
        return p;
    }

    // ---- the frame
    bool can(Upscaler u) override { return u == Upscaler::Own || u == Upscaler::GSR || upscalers().can(u); }
    std::string name(Upscaler u) override { return u == Upscaler::Own || u == Upscaler::GSR ? "" : upscalers().name(u); }
    std::string why(Upscaler u) override { return u == Upscaler::Own || u == Upscaler::GSR ? "" : upscalers().why(u); }
    bool upscale(Upscaler u, const Upscale& d) override {
        Frame& f = frames[cur];
        ID3D12GraphicsCommandList* c = f.cmd.Get();
        for (Texture* t : {d.color, d.depth, d.motion, d.mask}) if (t) barrier(c, (Tex*)t, 0, 1, 0, 1, t->d.format == Format::D32F ? DEPTH_READ : READ);
        barrier(c, (Tex*)d.out, 0, 1, 0, 1, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        const bool timed = queries && queryCount + 2 <= QUERIES;
        if (timed) { f.names.push_back("upscaling"); c->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount)); }
        auto res = [](Texture* t) { return t ? ((Tex*)t)->res.Get() : nullptr; };
        const bool ok = upscalers().run(u, d, {res(d.color), res(d.depth), res(d.motion), res(d.mask), res(d.out)}, c, [this](std::function<void()> fn) { later(std::move(fn)); });
        if (timed) { c->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount + 1)); queryCount += 2; }
        // it left its own things bound
        ID3D12DescriptorHeap* h = heap.Get();
        c->SetDescriptorHeaps(1, &h);
        c->SetGraphicsRootSignature(root.Get());
        for (int i = 0; i < 3; i++) if (constantsAt[i]) c->SetGraphicsRootConstantBufferView((UINT)i, constantsAt[i]);
        bound = nullptr;
        streamsDirty = true;
        built(c, res(d.out));
        return ok;
    }
    // ---- pictures between the frames: the game draws into pictures of its own, and a thread shows them and those between
    int most(Between b) override { return b == Between::Off || !window.native ? 0 : upscalers().most(b); }
    std::string name(Between b) override { return b == Between::Off ? "" : upscalers().name(b); }
    std::string why(Between b) override { return b == Between::Off ? "" : upscalers().why(b); }
    void between(Between b, int times) override {
        const int top = times > 1 ? most(b) : 0;
        wantBy = top < 2 ? Between::Off : b;
        wantTimes = wantBy == Between::Off ? 1 : std::clamp(times, 2, top);
    }
    Texture* lastBetween() override { return lastMade; }
    bool betweens() override { return presenter && !aside; }
    long long shownPictures() override { return pictures + (presenter ? presenter->shown() : 0); }
    void between(const Betweens& d) override {
        if (!betweens()) return;
        Frame& f = frames[cur];
        Tex* real = drawn[slot];
        barrier(f.cmd.Get(), real, 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
        barrier(f.cmd.Get(), plain, 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_DEST);
        f.cmd->CopyResource(plain->res.Get(), real->res.Get());
        told = d;
        hasTold = true;
    }
    /** At the end of a frame: works out the pictures between the last one and this. */
    int work() {
        Frame& f = frames[cur];
        ID3D12GraphicsCommandList* c = f.cmd.Get();
        const int want = timesNow - 1;
        if (!hasTold || !told.depth || !told.motion) { upscalers().stopBetween([this](std::function<void()> fn) { later(std::move(fn)); }); return 0; }       // a menu without a scene: every picture once
        Tex *real = drawn[slot], *depth = (Tex*)told.depth, *motion = (Tex*)told.motion;
        for (Tex* t : {real, plain, motion}) barrier(c, t, 0, 1, 0, 1, READ);
        barrier(c, depth, 0, 1, 0, 1, depth->d.format == Format::D32F ? DEPTH_READ : READ);
        Between12 r = {real->res.Get(), plain->res.Get(), depth->res.Get(), motion->res.Get(), {}};
        for (int i = 0; i < want; i++) { barrier(c, made[slot][i], 0, 1, 0, 1, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); r.out[i] = made[slot][i]->res.Get(); }
        const bool timed = queries && queryCount + 2 <= QUERIES;
        if (timed) { f.names.push_back("frame generation"); c->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount)); }
        const int n = upscalers().between(byNow, want, told, window.w, window.h, r, c, [this](std::function<void()> fn) { later(std::move(fn)); });
        if (timed) { c->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount + 1)); queryCount += 2; }
        for (int i = 0; i < n; i++) barrier(c, made[slot][i], 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
        return n;
    }
    /** Another way to show pictures needs another swap chain, and a window has only one at a time. */
    void change() {
        waitAll();
        if (presenter) { pictures += presenter->shown(); presenter.reset(); }
        if (scalers) scalers->stopBetween([](std::function<void()> fn) { fn(); });
        for (Tex*& t : back) if (t) { forget(t, nullptr); freeTargets(t); delete t; t = nullptr; }
        for (int s = 0; s < Presenter12::SLOTS; s++) { drop(drawn[s]); for (Tex*& t : made[s]) drop(t); }
        drop(plain);
        lastMade = nullptr;
        for (Frame& f : frames) { for (auto& fn : f.trash) fn(); f.trash.clear(); }
        if (queueFree) { CloseHandle(queueFree); queueFree = nullptr; }
        swap.Reset();
        taken = false;
        byNow = wantBy; timesNow = wantTimes;
        swapStale = true;
    }
    void drop(Tex*& t) { if (t) destroy(t); t = nullptr; }
    /** The game's side of the window while a thread shows it. */
    void makePresenter() {
        waitAll();
        swapStale = false;
        if (presenter) { pictures += presenter->shown(); presenter.reset(); }
        for (int s = 0; s < Presenter12::SLOTS; s++) { drop(drawn[s]); for (Tex*& t : made[s]) drop(t); }
        drop(plain);
        lastMade = nullptr;
        if (window.w < 1 || window.h < 1) return;
        BOOL can = FALSE;
        ComPtr<IDXGIFactory5> f5;
        if (SUCCEEDED(factory.As(&f5)) && SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &can, sizeof can))) tearing = can;
        try { presenter = std::make_unique<Presenter12>(dev.Get(), factory.Get(), (HWND)window.native, window.w, window.h, tearing); }
        catch (const std::exception& e) {                           // then without: the game goes on
            messages.push_back(std::string("Frame generation: ") + e.what());
            wantBy = byNow = Between::Off; wantTimes = timesNow = 1; swapStale = true;
            return;
        }
        for (int s = 0; s < Presenter12::SLOTS; s++) {
            drawn[s] = (Tex*)texture({window.w, window.h, Format::RGBA8, 1, 1, (uint8_t)(SAMPLED | TARGET), false, "window"}, nullptr);
            for (int i = 0; i + 1 < timesNow; i++) made[s][i] = (Tex*)texture({window.w, window.h, Format::RGBA8, 1, 1, (uint8_t)(SAMPLED | TARGET | WRITTEN), false, "between"}, nullptr);
        }
        plain = (Tex*)texture({window.w, window.h, Format::RGBA8, 1, 1, (uint8_t)(SAMPLED | TARGET), false, "window without signs"}, nullptr);
        slot = 0;
        told = {};
        hasTold = false;
    }
    std::unique_ptr<Presenter12> presenter;
    Between wantBy = Between::Off, byNow = Between::Off;
    int wantTimes = 1, timesNow = 1, slot = 0;
    Tex *drawn[Presenter12::SLOTS] = {}, *made[Presenter12::SLOTS][MOST_BETWEEN] = {}, *plain = nullptr;
    Betweens told;
    bool hasTold = false;
    long long pictures = 0;
    Tex* lastMade = nullptr;

    bool aside = false;                 // this frame is not for the window
    bool begin(bool forWindow) override {
        aside = !forWindow;
        if (window.native && !aside) {
            if (wantBy != byNow || wantTimes != timesNow) change();
            if (byNow != Between::Off) {
                if (swapStale || !presenter) makePresenter();
                if (!presenter) return byNow == Between::Off && window.w > 0 && window.h > 0 ? begin(forWindow) : false;
                presenter->waitFor(slot);
                hasTold = false;
            } else {
                if (swapStale || !swap) makeSwapchain();
                if (!swap || !back[0]) return false;
            }
            ready();
        }
        Frame& f = frames[cur];
        check(f.cmd->Reset(f.alloc.Get(), nullptr), "Reset");
        ID3D12DescriptorHeap* h = heap.Get();
        f.cmd->SetDescriptorHeaps(1, &h);
        f.cmd->SetGraphicsRootSignature(root.Get());
        for (auto& a : constantsAt) a = 0;
        recording = true;
        queryCount = 0;
        f.names.clear();
        bound = nullptr;
        return true;
    }
    void pass(const PassDesc& d) override {
        Frame& f = frames[cur];
        auto isTarget = [&](const Texture* t, int m, int l) {
            for (auto& c : d.color) if (c.tex == t && c.mip == m && c.layer == l) return true;
            return d.depth.tex == t && d.depth.mip == m && d.depth.layer == l;
        };
        for (Texture* t : d.reads) for (int l = 0; l < t->d.layers; l++) for (int m = 0; m < t->d.mips; m++) if (!isTarget(t, m, l)) barrier(f.cmd.Get(), (Tex*)t, m, 1, l, 1, t->d.format == Format::D32F ? DEPTH_READ : READ);
        D3D12_CPU_DESCRIPTOR_HANDLE rt[8], ds = {};
        int w = 0, h = 0;
        for (size_t i = 0; i < d.color.size(); i++) {
            const Target& c = d.color[i];
            barrier(f.cmd.Get(), (Tex*)c.tex, c.mip, 1, c.layer, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
            rt[i] = target((Tex*)c.tex, c.mip, c.layer, false);
            w = std::max(1, c.tex->d.w >> c.mip); h = std::max(1, c.tex->d.h >> c.mip);
        }
        if (d.depth.tex) {
            barrier(f.cmd.Get(), (Tex*)d.depth.tex, d.depth.mip, 1, d.depth.layer, 1, d.depthReadOnly ? DEPTH_READ : D3D12_RESOURCE_STATE_DEPTH_WRITE);
            ds = target((Tex*)d.depth.tex, d.depth.mip, d.depth.layer, d.depthReadOnly);
            w = std::max(1, d.depth.tex->d.w >> d.depth.mip); h = std::max(1, d.depth.tex->d.h >> d.depth.mip);
        }
        if (queries && queryCount + 2 <= QUERIES) { f.names.push_back(d.name); f.cmd->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount)); }
        f.cmd->OMSetRenderTargets((UINT)d.color.size(), rt, FALSE, d.depth.tex ? &ds : nullptr);
        for (size_t i = 0; i < d.color.size(); i++) if (d.color[i].load == Load::Clear) f.cmd->ClearRenderTargetView(rt[i], d.color[i].clear, 0, nullptr);
        if (d.depth.tex && d.depth.load == Load::Clear) f.cmd->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, d.depth.clear[0], 0, 0, nullptr);
        if (rayAt[0]) for (int i = 0; i < 3; i++) f.cmd->SetGraphicsRootShaderResourceView((UINT)(5 + i), rayAt[i]);
        viewport(0, 0, w, h);
        scissor(0, 0, w, h);
    }
    void viewport(int x, int y, int w, int h) override { const D3D12_VIEWPORT v = {(float)x, (float)y, (float)w, (float)h, 0, 1}; frames[cur].cmd->RSSetViewports(1, &v); }
    void scissor(int x, int y, int w, int h) override { const D3D12_RECT r = {std::max(0, x), std::max(0, y), std::max(0, x + w), std::max(0, y + h)}; frames[cur].cmd->RSSetScissorRects(1, &r); }
    void bind(Pipeline* pp) override {
        auto* p = (Pipe*)pp;
        frames[cur].cmd->SetPipelineState(p->p.Get());
        frames[cur].cmd->IASetPrimitiveTopology(p->lines ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (!bound || bound->layout != p->layout) streamsDirty = true;
        bound = p;
    }
    void bind(Set* s) override {
        D3D12_GPU_DESCRIPTOR_HANDLE h = heap->GetGPUDescriptorHandleForHeapStart();
        h.ptr += (UINT64)((SetX*)s)->first * step;
        frames[cur].cmd->SetGraphicsRootDescriptorTable((UINT)(3 + s->slot), h);
    }
    void constants(int slot, const void* data, size_t size) override {
        uint64_t at;
        Chunk& c = room(std::max<size_t>(size, 256), 256, at);
        memcpy(c.ptr + at, data, size);
        constantsAt[slot] = c.at + at;
        frames[cur].cmd->SetGraphicsRootConstantBufferView((UINT)slot, c.at + at);
    }
    void vertices(Buffer* b, int s, size_t offset) override { stream[s] = (Buf*)b; streamAt[s] = offset; streamsDirty = true; }
    void indices(Buffer* bb, bool wide, size_t offset) override {
        auto* b = (Buf*)bb;
        const D3D12_INDEX_BUFFER_VIEW v = {b->at + offset, (UINT)(b->size - offset), wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT};
        frames[cur].cmd->IASetIndexBuffer(&v);
    }
    void flush() {
        if (!streamsDirty || !bound) return;
        streamsDirty = false;
        const UINT stride = bound->layout == Layout::Flat ? 20 : bound->layout == Layout::Line ? 28 : 32;
        const int n = bound->layout == Layout::None ? 0 : bound->layout == Layout::MeshSkin ? 2 : 1;
        D3D12_VERTEX_BUFFER_VIEW v[2] = {};
        for (int i = 0; i < n; i++) if (stream[i]) v[i] = {stream[i]->at + streamAt[i], (UINT)(stream[i]->size - streamAt[i]), stride};
        if (n) frames[cur].cmd->IASetVertexBuffers(0, (UINT)n, v);
    }
    void draw(int count, int first, int instances) override { flush(); frames[cur].cmd->DrawInstanced((UINT)count, (UINT)instances, (UINT)first, 0); }
    void drawIndexed(int count, int first, int base, int instances) override { flush(); frames[cur].cmd->DrawIndexedInstanced((UINT)count, (UINT)instances, (UINT)first, base, 0); }
    void endPass() override {
        if (queries && queryCount + 2 <= QUERIES) { frames[cur].cmd->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES + queryCount + 1)); queryCount += 2; }
    }
    void collect() {
        if (!info) return;
        const UINT64 n = info->GetNumStoredMessages();
        for (UINT64 i = 0; i < n && messages.size() < 200; i++) {
            SIZE_T size = 0;
            info->GetMessage(i, nullptr, &size);
            std::vector<char> m(size);
            if (SUCCEEDED(info->GetMessage(i, (D3D12_MESSAGE*)m.data(), &size))) messages.push_back(((D3D12_MESSAGE*)m.data())->pDescription);
        }
        info->ClearStoredMessages();
    }
    void submit(bool frame) {
        Frame& f = frames[cur];
        std::vector<ID3D12CommandList*> l;
        if (f.uploading) { check(f.up->Close(), "the list of uploads"); l.push_back(f.up.Get()); f.uploading = false; }
        if (frame) { const HRESULT r = f.cmd->Close(); if (FAILED(r)) collect(); check(r, "the list of draws"); l.push_back(f.cmd.Get()); }
        if (!l.empty()) queue->ExecuteCommandLists((UINT)l.size(), l.data());
        f.fence = ++fenceNo;
        check(queue->Signal(fence.Get(), f.fence), "Signal");
    }
    void waitFor(uint64_t v) {
        if (fence->GetCompletedValue() < v) { fence->SetEventOnCompletion(v, event); WaitForSingleObject(event, INFINITE); }
        const HRESULT gone = dev->GetDeviceRemovedReason();
        if (FAILED(gone)) { collect(); check(gone, "the graphics device"); }
    }
    void advance() {
        cur = (cur + 1) % FRAMES;
        Frame& f = frames[cur];
        waitFor(f.fence);
        if (queryData && !f.names.empty()) {
            const size_t at = (size_t)(cur * QUERIES) * 8;
            D3D12_RANGE r = {at, at + f.names.size() * 16};
            char* p = nullptr;
            if (SUCCEEDED(queryData->Map(0, &r, (void**)&p))) {
                const uint64_t* t = (const uint64_t*)(p + at);
                passTimes.clear();
                for (size_t i = 0; i < f.names.size(); i++) passTimes.push_back({f.names[i], (float)((double)(t[i * 2 + 1] - t[i * 2]) * 1000.0 / (double)frequency)});
                D3D12_RANGE none = {0, 0};
                queryData->Unmap(0, &none);
            }
        }
        f.alloc->Reset();
        for (auto& fn : f.trash) fn();
        f.trash.clear();
        for (Chunk& c : f.chunks) c.used = 0;
        f.chunk = 0;
        f.raysUsed = 0;
        for (auto& a : rayAt) a = 0;
        collect();
    }
    void end(bool vsync) override {
        Frame& f = frames[cur];
        const bool slow = betweens();
        const int extra = slow ? work() : 0;
        if (slow) barrier(f.cmd.Get(), drawn[slot], 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
        if (swap && !aside) barrier(f.cmd.Get(), back[swap->GetCurrentBackBufferIndex()], 0, 1, 0, 1, D3D12_RESOURCE_STATE_PRESENT);
        if (queries && queryCount) f.cmd->ResolveQueryData(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(cur * QUERIES), (UINT)queryCount, queryData.Get(), (UINT64)(cur * QUERIES) * 8);
        recording = false;
        submit(true);
        if ((swap || slow) && !aside) shown();
        if (slow) {
            Presenter12::Job j;
            for (int i = 0; i < extra; i++) j.pictures[j.count++] = made[slot][i]->res.Get();
            j.pictures[j.count++] = drawn[slot]->res.Get();
            j.slot = slot; j.done = fence.Get(); j.value = f.fence; j.vsync = vsync;
            presenter->show(j);
            lastMade = extra ? made[slot][0] : nullptr;
            slot = (slot + 1) % Presenter12::SLOTS;
            check(presenter->failed(), "the thread of the screen");
        }
        if (swap && !aside) pictures++;
        if (swap && !aside) check(swap->Present(vsync ? 1 : 0, !vsync && tearing ? DXGI_PRESENT_ALLOW_TEARING : 0), "Present");
        if (!aside) taken = false;
        frameNo++;
        trimSets();
        advance();
    }

    // ---- the queue in front of the screen
    HANDLE queueFree = nullptr;
    bool taken = false;                     // there is room for this picture, it was waited for
    int allowed = 0;
    std::chrono::steady_clock::time_point readyAt{};
    void ready() override {
        if (taken) return;
        if (presenter) { presenter->waitRoom(); readyAt = std::chrono::steady_clock::now(); taken = true; return; }
        if (!queueFree || !swap) return;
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
        waitAll();
        swapStale = false;
        for (Tex*& t : back) if (t) { forget(t, nullptr); freeTargets(t); delete t; t = nullptr; }
        for (Frame& f : frames) { for (auto& fn : f.trash) fn(); f.trash.clear(); }
        if (window.w < 1 || window.h < 1) return;
        ComPtr<IDXGIFactory5> f5;
        BOOL can = FALSE;
        if (SUCCEEDED(factory.As(&f5)) && SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &can, sizeof can))) tearing = can;
        const UINT flags = (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0) | (queueFlag ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0);
        if (swap) check(swap->ResizeBuffers(BACK, (UINT)window.w, (UINT)window.h, DXGI_FORMAT_R8G8B8A8_UNORM, flags), "ResizeBuffers");
        else {
            DXGI_SWAP_CHAIN_DESC1 d = {};
            d.Width = (UINT)window.w; d.Height = (UINT)window.h; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = BACK; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Scaling = DXGI_SCALING_NONE; d.Flags = flags;
            ComPtr<IDXGISwapChain1> s;
            check(factory->CreateSwapChainForHwnd(queue.Get(), (HWND)window.native, &d, nullptr, nullptr, s.GetAddressOf()), "CreateSwapChainForHwnd");
            factory->MakeWindowAssociation((HWND)window.native, DXGI_MWA_NO_ALT_ENTER);
            check(s.As(&swap), "IDXGISwapChain3");
            openQueue();
        }
        for (int i = 0; i < BACK; i++) {
            auto* t = back[i] = new Tex;
            check(swap->GetBuffer((UINT)i, IID_PPV_ARGS(t->res.GetAddressOf())), "GetBuffer");
            t->d = {window.w, window.h, Format::RGBA8, 1, 1, TARGET, false, "window"};
            t->state = {D3D12_RESOURCE_STATE_PRESENT};
            t->window = true;
            t->id = nextId++;
        }
    }
    Texture* backbuffer() override { return presenter ? drawn[slot] : swap ? back[swap->GetCurrentBackBufferIndex()] : nullptr; }
    void resize(int w, int h) override { if (w != window.w || h != window.h) { window.w = w; window.h = h; swapStale = true; } }
    void waitAll() { const uint64_t v = ++fenceNo; queue->Signal(fence.Get(), v); waitFor(v); }
    void wait() override {
        if (frames[cur].uploading && !recording) { submit(false); advance(); }
        waitAll();
    }
    bool read(Texture* tt, std::vector<uint8_t>& out) override {
        auto* t = (Tex*)tt;
        const uint32_t row = (uint32_t)t->d.w * formatInfo(t->d.format).bytes, pitch = (row + 255) & ~255u;
        auto b = rawBuffer((uint64_t)pitch * (uint64_t)t->d.h, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        ID3D12GraphicsCommandList* c = uploads();
        const D3D12_RESOURCE_STATES before = t->state[0];
        barrier(c, t, 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
        src.pResource = t->res.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource = b.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint = {0, {t->d.format == Format::D32F ? DXGI_FORMAT_R32_FLOAT : dxgi(t->d.format), (UINT)t->d.w, (UINT)t->d.h, 1, pitch}};
        c->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        barrier(c, t, 0, 1, 0, 1, before);
        wait();
        char* p = nullptr;
        check(b->Map(0, nullptr, (void**)&p), "Map");
        out.resize((size_t)row * (size_t)t->d.h);
        for (int y = 0; y < t->d.h; y++) memcpy(&out[(size_t)y * row], p + (size_t)y * pitch, row);
        b->Unmap(0, nullptr);
        return true;
    }

    ~D3D12Device() override {
        if (!queue || !fence) return;
        try { waitAll(); } catch (...) {}
        presenter.reset();
        for (Frame& f : frames) { for (auto& fn : f.trash) fn(); f.trash.clear(); }
        scalers.reset();
        for (auto& s : sets) delete (SetX*)s.second;
        for (Tex* t : back) delete t;
        for (Tex* t : textures) delete t;
        for (Buf* b : buffers) delete b;
        if (event) CloseHandle(event);
    }
};

}  // namespace

std::unique_ptr<Device> createD3D12(const Options& o, std::string& error) {
    try { return std::make_unique<D3D12Device>(o); }
    catch (const std::exception& e) { error = e.what(); return nullptr; }
}

}  // namespace vxe::gpu
#endif

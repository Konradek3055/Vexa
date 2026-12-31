#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "dlss_d3d12.h"
#include "upscale_d3d12.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "../../third_party/fsr/framegeneration/include/ffx_framegeneration.h"
#include "../../third_party/fsr/upscalers/include/ffx_upscale.h"
#include "../../third_party/xess/xess/xess_d3d12.h"

namespace vxe::gpu {

namespace {

// from ffx_api_dx12.h of AMD's SDK (MIT), the only part of it that is needed here
constexpr uint64_t BACKEND_DX12 = 2;
struct BackendDX12 { ffxCreateContextDescHeader header; ID3D12Device* device; };

/** The folder `Engine/Upscalers` of a finished game, or `upscalers` beside the program; nothing is looked for elsewhere. */
std::wstring folder() {
    wchar_t path[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 2 - 80);
    if (!n || n >= MAX_PATH * 2 - 80) return L"";
    const std::wstring s(path, n);
    const std::wstring here = s.substr(0, s.find_last_of(L"\\/") + 1), game = here + L"Engine\\Upscalers";
    return GetFileAttributesW(game.c_str()) != INVALID_FILE_ATTRIBUTES ? game : here + L"upscalers";
}
HMODULE load(const wchar_t* name) {
    const std::wstring f = folder();
    return f.empty() ? nullptr : LoadLibraryExW((f + L"\\" + name).c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
}
template <class F> bool get(HMODULE m, F& f, const char* name) { f = (F)(void*)GetProcAddress(m, name); return f != nullptr; }

std::function<void(std::string)>* teller = nullptr;           // the libraries call plain functions
void fsrSays(uint32_t, const wchar_t* text) { std::string s; for (; text && *text; text++) s += *text < 128 ? (char)*text : '?'; if (teller) (*teller)("FSR: " + s); }
void xessSays(const char* text, xess_logging_level_t) { if (teller) (*teller)(std::string("XeSS: ") + text); }

}  // namespace

struct Upscalers12::Impl {
    ID3D12Device* dev;
    std::function<void(std::string)> say;
    struct Memory { ffxContext fsr = nullptr; xess_context_handle_t xess = nullptr; void* dlss = nullptr; int w = 0, h = 0, sceneW = 0, sceneH = 0; bool refused = false; bool any() const { return fsr || xess || dlss; } };
    std::map<std::pair<uint32_t, int>, Memory> memory;       // of a picture and an upscaler

    int fsrState = 0, xessState = 0, dlssState = 0;           // 0 not tried, 1 works, -1 does not
    int stops[4] = {};                                        // frames in a row that failed
    std::string reason[4];
    void tell(Upscaler u, const std::string& s) { if (reason[(int)u] != s) { reason[(int)u] = s; say(s); } }
    /** One bad frame is no reason to take an upscaler away; many in a row are. */
    bool stopped(Upscaler u, const std::string& s) {
        tell(u, s);
        if (++stops[(int)u] > 30) (u == Upscaler::FSR ? fsrState : u == Upscaler::XeSS ? xessState : dlssState) = -1;
        return false;
    }
#ifdef VXE_DLSS
    std::unique_ptr<Dlss12> dlss;
    bool openDlss() {
        if (dlssState) return dlssState > 0;
        dlssState = -1;
        const std::wstring f = folder();
        if (f.empty() || GetFileAttributesW((f + L"\\nvngx_dlss.dll").c_str()) == INVALID_FILE_ATTRIBUTES) { tell(Upscaler::DLSS, "nvngx_dlss.dll is not in the folder \"upscalers\" beside the program"); return false; }
        dlss = Dlss12::open(dev, f, [this](std::string s) { tell(Upscaler::DLSS, s); });
        if (dlss) dlssState = 1;
        return dlssState > 0;
    }
#else
    bool openDlss() { reason[(int)Upscaler::DLSS] = "This build is without DLSS. Run tools\\get_dlss.bat, then build.bat"; return false; }
#endif
    PfnFfxCreateContext fsrMake = nullptr;
    PfnFfxDestroyContext fsrDrop = nullptr;
    PfnFfxDispatch fsrRun = nullptr;
    PfnFfxQuery fsrAsk = nullptr;
    PfnFfxConfigure fsrSet = nullptr;
    std::string fsrName = "FSR";

    decltype(&xessD3D12CreateContext) xeMake = nullptr;
    decltype(&xessD3D12Init) xeInit = nullptr;
    decltype(&xessD3D12Execute) xeRun = nullptr;
    decltype(&xessDestroyContext) xeDrop = nullptr;
    decltype(&xessSetVelocityScale) xeSpeed = nullptr;
    decltype(&xessSetLoggingCallback) xeLog = nullptr;
    decltype(&xessGetVersion) xeVersion = nullptr;
    std::string xeName = "XeSS";

    ffxContext makeFsr(int w, int h, int maxW, int maxH) {
        BackendDX12 back = {};
        back.header.type = BACKEND_DX12;
        back.device = dev;
        ffxCreateContextDescUpscale d = {};
        d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        d.header.pNext = &back.header;
        d.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_DEPTH_INFINITE | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
        d.maxRenderSize = {(uint32_t)maxW, (uint32_t)maxH};
        d.maxUpscaleSize = {(uint32_t)w, (uint32_t)h};
        d.fpMessage = fsrSays;
        ffxContext c = nullptr;
        const ffxReturnCode_t r = fsrMake(&c, &d.header, nullptr);
        if (r != FFX_API_RETURN_OK) { tell(Upscaler::FSR, "FSR does not start on this card (" + std::to_string(r) + ")"); return nullptr; }
        return c;
    }
    bool openFsr() {
        if (fsrState) return fsrState > 0;
        fsrState = -1;
        reason[(int)Upscaler::FSR] = "The files of FSR are not in the folder \"upscalers\" beside the program";
        if (!load(L"amd_fidelityfx_upscaler_dx12.dll")) return false;               // first, so that the loader finds it by its name
        const HMODULE m = load(L"amd_fidelityfx_loader_dx12.dll");
        if (!m || !get(m, fsrMake, "ffxCreateContext") || !get(m, fsrDrop, "ffxDestroyContext") || !get(m, fsrRun, "ffxDispatch") || !get(m, fsrAsk, "ffxQuery")) return false;
        ffxContext c = makeFsr(64, 64, 64, 64);
        if (!c) return false;
        ffxQueryGetProviderVersion v = {};
        v.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        if (fsrAsk(&c, &v.header) == FFX_API_RETURN_OK && v.versionName) fsrName = std::string("FSR ") + v.versionName;
        fsrDrop(&c, nullptr);
        fsrState = 1;
        return true;
    }
    /** Which of its networks fits: they are trained for certain sizes of the scene, and the one for the full size only smooths. */
    static xess_quality_settings_t xessFor(int sceneW, int w) {
        const float times = (float)w / (float)std::max(1, sceneW);
        return times < 1.12f ? XESS_QUALITY_SETTING_AA : times < 1.4f ? XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS : times < 1.6f ? XESS_QUALITY_SETTING_ULTRA_QUALITY : times < 1.85f ? XESS_QUALITY_SETTING_QUALITY
             : times < 2.15f ? XESS_QUALITY_SETTING_BALANCED : times < 2.6f ? XESS_QUALITY_SETTING_PERFORMANCE : XESS_QUALITY_SETTING_ULTRA_PERFORMANCE;
    }
    xess_context_handle_t makeXess(int w, int h, int sceneW) {
        xess_context_handle_t c = nullptr;
        xess_result_t r = xeMake(dev, &c);
        if (r != XESS_RESULT_SUCCESS && r != XESS_RESULT_WARNING_OLD_DRIVER) { tell(Upscaler::XeSS, "XeSS does not start on this card (" + std::to_string((int)r) + ")"); return nullptr; }
        if (xeLog) xeLog(c, XESS_LOGGING_LEVEL_WARNING, xessSays);
        xess_d3d12_init_params_t i = {};
        i.outputResolution = {(uint32_t)w, (uint32_t)h};
        i.qualitySetting = xessFor(sceneW, w);
        i.initFlags = XESS_INIT_FLAG_INVERTED_DEPTH | XESS_INIT_FLAG_RESPONSIVE_PIXEL_MASK | XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE;
        r = xeInit(c, &i);
        if (r != XESS_RESULT_SUCCESS && r != XESS_RESULT_WARNING_OLD_DRIVER) { tell(Upscaler::XeSS, "XeSS does not start with this size (" + std::to_string((int)r) + ")"); xeDrop(c); return nullptr; }
        return c;
    }
    bool openXess() {
        if (xessState) return xessState > 0;
        xessState = -1;
        reason[(int)Upscaler::XeSS] = "libxess.dll is not in the folder \"upscalers\" beside the program";
        const HMODULE m = load(L"libxess.dll");
        if (!m || !get(m, xeMake, "xessD3D12CreateContext") || !get(m, xeInit, "xessD3D12Init") || !get(m, xeRun, "xessD3D12Execute") || !get(m, xeDrop, "xessDestroyContext") || !get(m, xeSpeed, "xessSetVelocityScale")) return false;
        get(m, xeLog, "xessSetLoggingCallback");
        xess_version_t v = {};
        if (get(m, xeVersion, "xessGetVersion") && xeVersion(&v) == XESS_RESULT_SUCCESS) xeName = "XeSS " + std::to_string(v.major) + "." + std::to_string(v.minor);
        xess_context_handle_t c = nullptr;
        const xess_result_t r = xeMake(dev, &c);
        if (r != XESS_RESULT_SUCCESS && r != XESS_RESULT_WARNING_OLD_DRIVER) { tell(Upscaler::XeSS, r == XESS_RESULT_ERROR_UNSUPPORTED_DRIVER ? "XeSS needs a newer driver of the graphics card" : "XeSS does not start on this card (" + std::to_string((int)r) + ")"); return false; }
        xeDrop(c);
        xessState = 1;
        return true;
    }
    // ---- pictures between the frames
    struct Middle { Between by = Between::Off; ffxContext fsr = nullptr; void* dlss = nullptr; int w = 0, h = 0, sceneW = 0, sceneH = 0; bool refused = false; };
    Middle middle;
    int middleState[3] = {}, middleStops[3] = {}, middleMost[3] = {};      // as fsrState
    std::string middleName[3], middleReason[3];
    uint64_t middleFrame = 0;
    void tell(Between b, const std::string& s) { if (middleReason[(int)b] != s) { middleReason[(int)b] = s; say(s); } }
    bool openBetween(Between b) {
        const int i = (int)b;
        if (b == Between::Off || middleState[i]) return middleState[i] > 0;
        middleState[i] = -1;
        if (b == Between::DLSS) {
#ifdef VXE_DLSS
            const std::wstring f = folder();
            if (f.empty() || GetFileAttributesW((f + L"\\nvngx_dlssg.dll").c_str()) == INVALID_FILE_ATTRIBUTES) { tell(b, "nvngx_dlssg.dll is not in the folder \"upscalers\" beside the program"); return false; }
            if (!openDlss()) { middleReason[i] = reason[(int)Upscaler::DLSS]; return false; }
            std::string no;
            middleMost[i] = dlss->most(no);
            if (middleMost[i] < 2) { tell(b, no); return false; }
            middleName[i] = "DLSS Frame Generation";
#else
            middleReason[i] = "This build is without DLSS. Run tools\\get_dlss.bat, then build.bat";
            return false;
#endif
        } else {
            middleReason[i] = "The files of FSR frame generation are not in the folder \"upscalers\" beside the program";
            if (!load(L"amd_fidelityfx_framegeneration_dx12.dll")) return false;
            const HMODULE m = load(L"amd_fidelityfx_loader_dx12.dll");
            if (!m || !get(m, fsrMake, "ffxCreateContext") || !get(m, fsrDrop, "ffxDestroyContext") || !get(m, fsrRun, "ffxDispatch") || !get(m, fsrAsk, "ffxQuery") || !get(m, fsrSet, "ffxConfigure")) return false;
            ffxContext c = makeMiddle(256, 256, 256, 256);
            if (!c) return false;
            ffxQueryGetProviderVersion v = {};
            v.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
            middleName[i] = "FSR Frame Generation";
            if (fsrAsk(&c, &v.header) == FFX_API_RETURN_OK && v.versionName) middleName[i] += std::string(" ") + v.versionName;
            fsrDrop(&c, nullptr);
            middleMost[i] = 2;
        }
        middleReason[i].clear();
        middleState[i] = 1;
        return true;
    }
    ffxContext makeMiddle(int w, int h, int sceneW, int sceneH) {
        BackendDX12 back = {};
        back.header.type = BACKEND_DX12;
        back.device = dev;
        ffxCreateContextDescFrameGenerationVersion v = {};
        v.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_VERSION;
        v.header.pNext = &back.header;
        v.version = FFX_FRAMEGENERATION_VERSION;
        ffxCreateContextDescFrameGeneration d = {};
        d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        d.header.pNext = &v.header;
        d.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED | FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE;
        d.displaySize = {(uint32_t)w, (uint32_t)h};
        d.maxRenderSize = {(uint32_t)sceneW, (uint32_t)sceneH};
        d.backBufferFormat = FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
        ffxContext c = nullptr;
        const ffxReturnCode_t r = fsrMake(&c, &d.header, nullptr);
        if (r != FFX_API_RETURN_OK) { tell(Between::FSR, "FSR frame generation does not start on this card (" + std::to_string(r) + ")"); return nullptr; }
        return c;
    }
    void drop(Middle& m) {
        if (m.fsr) fsrDrop(&m.fsr, nullptr);
#ifdef VXE_DLSS
        if (m.dlss && dlss) dlss->drop(m.dlss);
#endif
        m = {};
    }
    void drop(Memory& m) {
        if (m.fsr) fsrDrop(&m.fsr, nullptr);
        if (m.xess) xeDrop(m.xess);
#ifdef VXE_DLSS
        if (m.dlss && dlss) dlss->drop(m.dlss);
#endif
        m = {};
    }
    static FfxApiResource picture(ID3D12Resource* r, const Texture* t, uint32_t format, uint32_t usage, uint32_t state) {
        FfxApiResource o = {};
        if (!r) return o;
        o.resource = r;
        o.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
        o.description.format = format;
        o.description.width = (uint32_t)t->d.w; o.description.height = (uint32_t)t->d.h; o.description.depth = 1; o.description.mipCount = (uint32_t)t->d.mips;
        o.description.usage = usage;
        o.state = state;
        return o;
    }
};

Upscalers12::Upscalers12(ID3D12Device* d, std::function<void(std::string)> say) : p(std::make_unique<Impl>()) { p->dev = d; p->say = std::move(say); }
Upscalers12::~Upscalers12() { teller = &p->say; p->drop(p->middle); for (auto& m : p->memory) p->drop(m.second); teller = nullptr; }

bool Upscalers12::can(Upscaler u) { teller = &p->say; return u == Upscaler::FSR ? p->openFsr() : u == Upscaler::XeSS ? p->openXess() : u == Upscaler::DLSS ? p->openDlss() : false; }
std::string Upscalers12::why(Upscaler u) { return can(u) ? "" : p->reason[(int)u]; }
std::string Upscalers12::name(Upscaler u) { return !can(u) ? "" : u == Upscaler::FSR ? p->fsrName : u == Upscaler::XeSS ? p->xeName : "NVIDIA DLSS"; }

bool Upscalers12::run(Upscaler u, const Upscale& d, const Upscale12& r, ID3D12GraphicsCommandList* list, const std::function<void(std::function<void()>)>& later) {
    if (!can(u) || d.out->d.w < 64 || d.out->d.h < 64 || d.w < 32 || d.h < 32) return false;       // a window that is only opening
    Impl::Memory& m = p->memory[{d.out->id, (int)u}];
    const int w = d.out->d.w, h = d.out->d.h;
    bool fresh = false;
    const bool other = m.w != w || m.h != h || ((m.dlss || m.refused) && (m.sceneW != d.w || m.sceneH != d.h)) || (m.xess && Impl::xessFor(m.sceneW, w) != Impl::xessFor(d.w, w));
    if (m.refused && !other) return false;                                          // this size does not go, the next one may
    if (!m.any() || other) {
        if (m.any()) later([q = p.get(), old = m]() mutable { q->drop(old); });
        m = {};
        if (u == Upscaler::FSR) m.fsr = p->makeFsr(w, h, w, h);
        else if (u == Upscaler::XeSS) m.xess = p->makeXess(w, h, d.w);
#ifdef VXE_DLSS
        else m.dlss = p->dlss->make(list, d.w, d.h, w, h);
#endif
        m.w = w; m.h = h; m.sceneW = d.w; m.sceneH = d.h;
        if (!m.any()) { m.refused = true; return false; }
        fresh = true;
    }
    if (u == Upscaler::FSR) {
        ffxDispatchDescUpscale x = {};
        x.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        x.commandList = list;
        const uint32_t in = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
        x.color = Impl::picture(r.color, d.color, FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_USAGE_RENDERTARGET, in);
        x.depth = Impl::picture(r.depth, d.depth, FFX_API_SURFACE_FORMAT_R32_FLOAT, FFX_API_RESOURCE_USAGE_DEPTHTARGET, in);
        x.motionVectors = Impl::picture(r.motion, d.motion, FFX_API_SURFACE_FORMAT_R16G16_FLOAT, FFX_API_RESOURCE_USAGE_RENDERTARGET, in);
        x.reactive = Impl::picture(r.mask, d.mask, FFX_API_SURFACE_FORMAT_R8_UNORM, FFX_API_RESOURCE_USAGE_RENDERTARGET, in);
        x.output = Impl::picture(r.out, d.out, FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_USAGE_UAV, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        x.jitterOffset = {d.jitterX, d.jitterY};
        x.motionVectorScale = {-(float)d.w, -(float)d.h};                           // ours point from the last frame to this one
        x.renderSize = {(uint32_t)d.w, (uint32_t)d.h};
        x.upscaleSize = {(uint32_t)w, (uint32_t)h};
        x.enableSharpening = false;                                                 // the engine sharpens at the end
        x.frameTimeDelta = std::fmin(std::fmax(d.seconds * 1000, 1.0f), 200.0f);
        x.preExposure = 1;
        x.reset = d.reset || fresh;
        x.cameraNear = d.nearPlane;
        x.cameraFar = 3.4e38f;
        x.cameraFovAngleVertical = d.fov;
        x.viewSpaceToMetersFactor = 1;
        const ffxReturnCode_t e = p->fsrRun(&m.fsr, &x.header);
        if (e != FFX_API_RETURN_OK) return p->stopped(u, "FSR stopped (" + std::to_string(e) + ")");
        p->stops[(int)u] = 0;
        return true;
    }
#ifdef VXE_DLSS
    if (u == Upscaler::DLSS) {
        if (!p->dlss->run(m.dlss, d, r, list, d.reset || fresh)) return p->stopped(u, p->reason[(int)u]);
        p->stops[(int)u] = 0;
        return true;
    }
#endif
    xess_d3d12_execute_params_t x = {};
    x.pColorTexture = r.color;
    x.pVelocityTexture = r.motion;
    x.pDepthTexture = r.depth;
    x.pResponsivePixelMaskTexture = r.mask;
    x.pOutputTexture = r.out;
    x.jitterOffsetX = d.jitterX;
    x.jitterOffsetY = d.jitterY;
    x.exposureScale = 1;
    x.resetHistory = d.reset || fresh;
    x.inputWidth = (uint32_t)d.w;
    x.inputHeight = (uint32_t)d.h;
    p->xeSpeed(m.xess, -(float)d.w, -(float)d.h);
    const xess_result_t e = p->xeRun(m.xess, list, &x);
    if (e != XESS_RESULT_SUCCESS && e != XESS_RESULT_WARNING_OLD_DRIVER) return p->stopped(u, "XeSS stopped (" + std::to_string((int)e) + ")");
    p->stops[(int)u] = 0;
    return true;
}

int Upscalers12::most(Between b) { teller = &p->say; return p->openBetween(b) ? p->middleMost[(int)b] : 0; }
std::string Upscalers12::name(Between b) { return most(b) ? p->middleName[(int)b] : ""; }
std::string Upscalers12::why(Between b) { return most(b) ? "" : p->middleReason[(int)b]; }
void Upscalers12::stopBetween(const std::function<void(std::function<void()>)>& later) {
    if (p->middle.fsr || p->middle.dlss) later([q = p.get(), old = p->middle]() mutable { q->drop(old); });
    p->middle = {};
}
int Upscalers12::between(Between b, int want, const Betweens& d, int w, int h, const Between12& r, ID3D12GraphicsCommandList* list, const std::function<void(std::function<void()>)>& later) {
    p->middleFrame++;
    if (!most(b) || w < 256 || h < 128 || d.w < 64 || d.h < 64) return 0;
    want = std::min({want, p->middleMost[(int)b] - 1, MOST_BETWEEN});
    Impl::Middle& m = p->middle;
    bool fresh = false;
    if (m.by != b || m.w != w || m.h != h || m.sceneW != d.w || m.sceneH != d.h) {
        stopBetween(later);
        m.by = b; m.w = w; m.h = h; m.sceneW = d.w; m.sceneH = d.h;
        if (b == Between::FSR) m.fsr = p->makeMiddle(w, h, d.w, d.h);
#ifdef VXE_DLSS
        else m.dlss = p->dlss->makeBetween(list, w, h, d.w, d.h);
#endif
        m.refused = !m.fsr && !m.dlss;
        fresh = true;
    }
    if (m.refused) return 0;
    const auto failed = [&](const std::string& s) { p->tell(b, s); if (++p->middleStops[(int)b] > 30) p->middleState[(int)b] = -1; return 0; };
#ifdef VXE_DLSS
    if (b == Between::DLSS) {
        std::string no;
        if (!p->dlss->between(m.dlss, want, d, r, list, d.reset || fresh, no)) return failed(no);
        p->middleStops[(int)b] = 0;
        return want;
    }
#endif
    const uint32_t in = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
    const auto window = [&](ID3D12Resource* x, uint32_t state, uint32_t use) {
        TexDesc t; t.w = w; t.h = h;
        Texture like; like.d = t;
        return Impl::picture(x, &like, FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM, use, state);
    };
    ffxConfigureDescFrameGeneration c = {};
    c.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    c.frameGenerationEnabled = true;
    c.HUDLessColor = window(r.plain, in, FFX_API_RESOURCE_USAGE_RENDERTARGET);
    c.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;                     // the engine shows the pictures itself
    c.generationRect = {0, 0, w, h};
    c.frameID = p->middleFrame;
    ffxReturnCode_t e = p->fsrSet(&m.fsr, &c.header);
    if (e != FFX_API_RETURN_OK) return failed("FSR frame generation stopped (" + std::to_string(e) + ")");
    ffxDispatchDescFrameGenerationPrepareV2 x = {};
    x.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2;
    x.frameID = p->middleFrame;
    x.commandList = list;
    x.renderSize = {(uint32_t)d.w, (uint32_t)d.h};
    x.jitterOffset = {d.jitterX, d.jitterY};
    x.motionVectorScale = {-(float)d.w, -(float)d.h};                                   // ours point from the last frame to this one
    x.frameTimeDelta = std::fmin(std::fmax(d.seconds * 1000, 1.0f), 200.0f);
    x.reset = d.reset || fresh;
    x.cameraNear = d.nearPlane;
    x.cameraFar = 3.4e38f;
    x.cameraFovAngleVertical = d.fov;
    x.viewSpaceToMetersFactor = 1;
    x.depth = Impl::picture(r.depth, d.depth, FFX_API_SURFACE_FORMAT_R32_FLOAT, FFX_API_RESOURCE_USAGE_DEPTHTARGET, in);
    x.motionVectors = Impl::picture(r.motion, d.motion, FFX_API_SURFACE_FORMAT_R16G16_FLOAT, FFX_API_RESOURCE_USAGE_RENDERTARGET, in);
    for (int i = 0; i < 3; i++) { x.cameraPosition[i] = d.at[i]; x.cameraUp[i] = d.up[i]; x.cameraRight[i] = d.right[i]; x.cameraForward[i] = d.ahead[i]; }
    e = p->fsrRun(&m.fsr, &x.header);
    if (e == FFX_API_RETURN_OK) {
        ffxDispatchDescFrameGeneration y = {};
        y.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
        y.commandList = list;
        y.presentColor = window(r.shown, in, FFX_API_RESOURCE_USAGE_RENDERTARGET);
        y.outputs[0] = window(r.out[0], FFX_API_RESOURCE_STATE_UNORDERED_ACCESS, FFX_API_RESOURCE_USAGE_UAV);
        y.numGeneratedFrames = 1;
        y.reset = d.reset || fresh;
        y.backbufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        y.minMaxLuminance[1] = 200;
        y.generationRect = {0, 0, w, h};
        y.frameID = p->middleFrame;
        e = p->fsrRun(&m.fsr, &y.header);
    }
    if (e != FFX_API_RETURN_OK) return failed("FSR frame generation stopped (" + std::to_string(e) + ")");
    p->middleStops[(int)b] = 0;
    return 1;
}

void Upscalers12::forget(uint32_t picture, const std::function<void(std::function<void()>)>& later) {
    for (int u = 0; u < 4; u++) if (const auto it = p->memory.find({picture, u}); it != p->memory.end()) {
        later([q = p.get(), old = it->second]() mutable { q->drop(old); });
        p->memory.erase(it);
    }
}

}  // namespace vxe::gpu
#endif

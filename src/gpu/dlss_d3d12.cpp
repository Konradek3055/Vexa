#if defined(_WIN32) && defined(VXE_DLSS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "dlss_d3d12.h"

#include <algorithm>
#include <cmath>

#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>

namespace vxe::gpu {

namespace {
// names this engine towards NVIDIA; a project that gets an identifier of its own from them puts it here
constexpr const char* PROJECT = "7c1f3c52-6f0e-4a57-9d0b-5b1a4e3c9a10";
std::string code(NVSDK_NGX_Result r) { char t[24]; snprintf(t, sizeof t, "0x%08x", (unsigned)r); return t; }
}

std::unique_ptr<Dlss12> Dlss12::open(ID3D12Device* d, const std::wstring& libraries, const std::function<void(std::string)>& say) {
    // its notes go to the folder for temporary files
    wchar_t temp[MAX_PATH + 1] = L".";
    GetTempPathW(MAX_PATH, temp);
    const wchar_t* folders[] = {libraries.c_str()};
    NVSDK_NGX_FeatureCommonInfo info = {};
    info.PathListInfo.Path = folders;
    info.PathListInfo.Length = 1;
    info.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_OFF;
    NVSDK_NGX_Result r = NVSDK_NGX_D3D12_Init_with_ProjectID(PROJECT, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "0.3", temp, d, &info);
    if (NVSDK_NGX_FAILED(r)) { say("DLSS needs a GeForce RTX card and its driver (" + code(r) + ")"); return nullptr; }
    NVSDK_NGX_Parameter* p = nullptr;
    r = NVSDK_NGX_D3D12_GetCapabilityParameters(&p);
    int can = 0, old = 0;
    if (NVSDK_NGX_SUCCEED(r) && p) {
        p->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &can);
        p->Get(NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &old);
    }
    if (!can) {
        say(old ? "DLSS needs a newer driver of the graphics card" : "DLSS does not work on this card");
        if (p) NVSDK_NGX_D3D12_DestroyParameters(p);
        NVSDK_NGX_D3D12_Shutdown1(d);
        return nullptr;
    }
    std::unique_ptr<Dlss12> o(new Dlss12);
    o->dev = d;
    o->parameters = p;
    o->say = say;
    return o;
}
Dlss12::~Dlss12() {
    if (parameters) NVSDK_NGX_D3D12_DestroyParameters((NVSDK_NGX_Parameter*)parameters);
    if (dev) NVSDK_NGX_D3D12_Shutdown1(dev);
}

void* Dlss12::make(ID3D12GraphicsCommandList* list, int w, int h, int outW, int outH) {
    const float part = (float)w / (float)std::max(1, outW);
    NVSDK_NGX_DLSS_Create_Params c = {};
    c.Feature.InWidth = (unsigned)w; c.Feature.InHeight = (unsigned)h;
    c.Feature.InTargetWidth = (unsigned)outW; c.Feature.InTargetHeight = (unsigned)outH;
    c.Feature.InPerfQualityValue = part > 0.9f ? NVSDK_NGX_PerfQuality_Value_DLAA : part > 0.62f ? NVSDK_NGX_PerfQuality_Value_MaxQuality : part > 0.54f ? NVSDK_NGX_PerfQuality_Value_Balanced : part > 0.4f ? NVSDK_NGX_PerfQuality_Value_MaxPerf : NVSDK_NGX_PerfQuality_Value_UltraPerformance;
    c.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    NVSDK_NGX_Handle* f = nullptr;
    const NVSDK_NGX_Result r = NGX_D3D12_CREATE_DLSS_EXT(list, 1, 1, &f, (NVSDK_NGX_Parameter*)parameters, &c);
    if (NVSDK_NGX_FAILED(r)) { say("DLSS does not start with this size (" + code(r) + ")"); return nullptr; }
    return f;
}
void Dlss12::drop(void* f) { if (f) NVSDK_NGX_D3D12_ReleaseFeature((NVSDK_NGX_Handle*)f); }

bool Dlss12::run(void* f, const Upscale& d, const Upscale12& r, ID3D12GraphicsCommandList* list, bool reset) {
    NVSDK_NGX_D3D12_DLSS_Eval_Params e = {};
    e.Feature.pInColor = r.color;
    e.Feature.pInOutput = r.out;
    e.pInDepth = r.depth;
    e.pInMotionVectors = r.motion;
    e.pInBiasCurrentColorMask = r.mask;
    e.InJitterOffsetX = d.jitterX;
    e.InJitterOffsetY = d.jitterY;
    e.InRenderSubrectDimensions = {(unsigned)d.w, (unsigned)d.h};
    e.InReset = reset ? 1 : 0;
    e.InMVScaleX = -(float)d.w;                      // ours point from the last frame to this one
    e.InMVScaleY = -(float)d.h;
    e.InPreExposure = 1;
    e.InExposureScale = 1;
    e.InFrameTimeDeltaInMsec = std::clamp(d.seconds * 1000, 1.0f, 200.0f);
    const NVSDK_NGX_Result q = NGX_D3D12_EVALUATE_DLSS_EXT(list, (NVSDK_NGX_Handle*)f, (NVSDK_NGX_Parameter*)parameters, &e);
    if (NVSDK_NGX_FAILED(q)) { say("DLSS stopped (" + code(q) + ")"); return false; }
    return true;
}

}  // namespace vxe::gpu
#endif

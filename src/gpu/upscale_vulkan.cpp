#include "upscale_vulkan.h"

#include <cfloat>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <host/backends/vk/ffxm_vk.h>
#include <host/ffxm_fsr2.h>

// the functions that Arm's sources call by name, see third_party/arm_asr/include/vulkan/vulkan.h
PFN_vkGetDeviceProcAddr asr_vkGetDeviceProcAddr = nullptr;
PFN_vkEnumerateDeviceExtensionProperties asr_vkEnumerateDeviceExtensionProperties = nullptr;
PFN_vkGetPhysicalDeviceMemoryProperties asr_vkGetPhysicalDeviceMemoryProperties = nullptr;
PFN_vkGetPhysicalDeviceProperties2 asr_vkGetPhysicalDeviceProperties2 = nullptr;
PFN_vkGetPhysicalDeviceFeatures2 asr_vkGetPhysicalDeviceFeatures2 = nullptr;
PFN_vkCmdSetViewport asr_vkCmdSetViewport = nullptr;
PFN_vkCmdSetScissor asr_vkCmdSetScissor = nullptr;

namespace vxe::gpu {

namespace {

std::function<void(std::string)>* teller = nullptr;           // the library calls a plain function
void says(arm::FfxmMsgType, const wchar_t* text) { std::string s; for (; text && *text; text++) s += *text < 128 ? (char)*text : '?'; if (teller) (*teller)("Arm ASR: " + s); }

bool names(PFN_vkGetInstanceProcAddr ask, VkInstance inst) {
    const auto get = [&](auto& f, const char* n) { f = (std::remove_reference_t<decltype(f)>)ask(inst, n); return f != nullptr; };
    return get(asr_vkGetDeviceProcAddr, "vkGetDeviceProcAddr") && get(asr_vkEnumerateDeviceExtensionProperties, "vkEnumerateDeviceExtensionProperties") &&
           get(asr_vkGetPhysicalDeviceMemoryProperties, "vkGetPhysicalDeviceMemoryProperties") && get(asr_vkGetPhysicalDeviceProperties2, "vkGetPhysicalDeviceProperties2") &&
           get(asr_vkGetPhysicalDeviceFeatures2, "vkGetPhysicalDeviceFeatures2") && get(asr_vkCmdSetViewport, "vkCmdSetViewport") && get(asr_vkCmdSetScissor, "vkCmdSetScissor");
}

/** Everything of one picture: Arm's memory for its Vulkan part and the state of the upscaler. */
struct Memory {
    std::vector<uint64_t> scratch;
    arm::FfxmFsr2Context fsr;
    int w = 0, h = 0, mode = 0;
    bool alive = false;
    ~Memory() { if (alive) arm::ffxmFsr2ContextDestroy(&fsr); }
};

}  // namespace

struct ArmUpscaler::Impl {
    VkPhysicalDevice phys;
    VkDevice dev;
    std::function<void(std::string)> say;
    bool phone, ok = true;
    std::map<uint32_t, std::shared_ptr<Memory>> memory;

    std::shared_ptr<Memory> make(int w, int h, int mode) {
        auto m = std::make_shared<Memory>();
        arm::VkDeviceContext c{dev, phys, asr_vkGetDeviceProcAddr};
        m->scratch.resize(arm::ffxmGetScratchMemorySizeVK(phys, 1) / 8 + 1);
        arm::FfxmFsr2ContextDescription d = {};
        arm::FfxmErrorCode e = arm::ffxmGetInterfaceVK(&d.backendInterface, arm::ffxmGetDeviceVK(&c), m->scratch.data(), m->scratch.size() * 8, 1);
        if (e == arm::FFXM_OK) {
            d.qualityMode = (arm::FfxmFsr2ShaderQualityMode)mode;
            d.flags = arm::FFXM_FSR2_ENABLE_HIGH_DYNAMIC_RANGE | arm::FFXM_FSR2_ENABLE_DEPTH_INVERTED | arm::FFXM_FSR2_ENABLE_DEPTH_INFINITE | arm::FFXM_FSR2_ENABLE_AUTO_EXPOSURE | arm::FFXM_FSR2_ENABLE_DYNAMIC_RESOLUTION;
            d.maxRenderSize = d.displaySize = {(uint32_t)w, (uint32_t)h};
            d.fpMessage = says;
            memset(&m->fsr, 0, sizeof m->fsr);
            e = arm::ffxmFsr2ContextCreate(&m->fsr, &d);
        }
        if (e != arm::FFXM_OK) { say("Arm ASR does not start on this card (" + std::to_string((int)e) + ")"); return nullptr; }
        m->alive = true;
        m->w = w; m->h = h; m->mode = mode;
        return m;
    }
};

bool ArmUpscaler::possible(PFN_vkGetInstanceProcAddr ask, VkInstance inst, VkPhysicalDevice phys) {
    if (!names(ask, inst)) return false;
    uint32_t n = 0;
    asr_vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> have(n);
    asr_vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, have.data());
    for (const char* x : {"VK_KHR_spirv_1_4", "VK_KHR_shader_float_controls", "VK_KHR_shader_float16_int8", "VK_KHR_shader_subgroup_extended_types"}) {
        bool found = false;
        for (auto& e : have) found |= !strcmp(e.extensionName, x);
        if (!found) return false;
    }
    VkPhysicalDeviceShaderSubgroupExtendedTypesFeatures ext{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_EXTENDED_TYPES_FEATURES};
    VkPhysicalDeviceShaderFloat16Int8Features half{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES, &ext};
    VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &half, {}};
    asr_vkGetPhysicalDeviceFeatures2(phys, &f);
    VkPhysicalDeviceSubgroupProperties sub{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 pr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sub, {}};
    asr_vkGetPhysicalDeviceProperties2(phys, &pr);
    return half.shaderFloat16 && ext.shaderSubgroupExtendedTypes && f.features.shaderInt16 && f.features.fragmentStoresAndAtomics && f.features.shaderStorageImageExtendedFormats &&
           (sub.supportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT) && (sub.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT);
}

ArmUpscaler::ArmUpscaler(PFN_vkGetInstanceProcAddr ask, VkInstance inst, VkPhysicalDevice phys, VkDevice dev, std::function<void(std::string)> say, bool phone) : p(std::make_shared<Impl>()) {
    p->phys = phys; p->dev = dev; p->say = std::move(say); p->phone = phone;
    p->ok = names(ask, inst);
}
ArmUpscaler::~ArmUpscaler() { teller = &p->say; p->memory.clear(); teller = nullptr; }
bool ArmUpscaler::works() const { return p->ok; }

bool ArmUpscaler::run(const Upscale& d, const UpscaleVk& r, VkCommandBuffer cmd, const std::function<void(std::function<void()>)>& later) {
    if (!p->ok) return false;
    teller = &p->say;
    const int w = d.out->d.w, h = d.out->d.h;
    const float part = (float)d.w / (float)std::max(1, w);
    // its shaders come in four kinds: the smaller the scene, the more they may leave out
    const int mode = part > 0.55f ? p->phone ? arm::FFXM_FSR2_SHADER_QUALITY_MODE_BALANCED : arm::FFXM_FSR2_SHADER_QUALITY_MODE_QUALITY : part > 0.4f ? p->phone ? arm::FFXM_FSR2_SHADER_QUALITY_MODE_PERFORMANCE : arm::FFXM_FSR2_SHADER_QUALITY_MODE_BALANCED : arm::FFXM_FSR2_SHADER_QUALITY_MODE_PERFORMANCE;
    std::shared_ptr<Memory>& m = p->memory[d.out->id];
    bool fresh = false;
    if (!m || m->w != w || m->h != h || m->mode != mode) {
        if (m) later([old = std::move(m)]() mutable { old.reset(); });
        m = p->make(w, h, mode);
        if (!m) { p->ok = false; return false; }
        fresh = true;
    }
    const auto picture = [](VkImage i, const Texture* t, arm::FfxmSurfaceFormat f, int usage) {
        arm::FfxmResourceDescription o = {};
        o.type = arm::FFXM_RESOURCE_TYPE_TEXTURE2D;
        o.format = f;
        o.width = (uint32_t)t->d.w; o.height = (uint32_t)t->d.h; o.depth = 1; o.mipCount = 1;
        o.usage = (arm::FfxmResourceUsage)usage;
        return arm::ffxmGetResourceVK((void*)i, o, nullptr, arm::FFXM_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    };
    arm::FfxmFsr2DispatchDescription x = {};
    x.commandList = arm::ffxmGetCommandListVK(cmd);
    x.color = picture(r.color, d.color, arm::FFXM_SURFACE_FORMAT_R16G16B16A16_FLOAT, arm::FFXM_RESOURCE_USAGE_READ_ONLY);
    x.depth = picture(r.depth, d.depth, arm::FFXM_SURFACE_FORMAT_R32_FLOAT, arm::FFXM_RESOURCE_USAGE_DEPTHTARGET);
    x.motionVectors = picture(r.motion, d.motion, arm::FFXM_SURFACE_FORMAT_R16G16_FLOAT, arm::FFXM_RESOURCE_USAGE_READ_ONLY);
    x.reactive = picture(r.mask, d.mask, arm::FFXM_SURFACE_FORMAT_R8_UNORM, arm::FFXM_RESOURCE_USAGE_READ_ONLY);
    x.output = picture(r.out, d.out, arm::FFXM_SURFACE_FORMAT_R16G16B16A16_FLOAT, arm::FFXM_RESOURCE_USAGE_RENDERTARGET | arm::FFXM_RESOURCE_USAGE_UAV);
    x.jitterOffset = {d.jitterX, d.jitterY};
    x.motionVectorScale = {-(float)d.w, -(float)d.h};                               // ours point from the last frame to this one
    x.renderSize = {(uint32_t)d.w, (uint32_t)d.h};
    x.frameTimeDelta = std::fmin(std::fmax(d.seconds * 1000, 1.0f), 200.0f);
    x.preExposure = 1;
    x.reset = d.reset || fresh;
    x.cameraNear = FLT_MAX;                                                         // far and near the other way round, as FSR 2 wants it for reversed depth
    x.cameraFar = d.nearPlane;
    x.cameraFovAngleVertical = d.fov;
    x.viewSpaceToMetersFactor = 1;
    const arm::FfxmErrorCode e = arm::ffxmFsr2ContextDispatch(&m->fsr, &x);
    if (e != arm::FFXM_OK) { p->say("Arm ASR stopped (" + std::to_string((int)e) + ")"); p->ok = false; return false; }
    return true;
}

void ArmUpscaler::forget(uint32_t picture, const std::function<void(std::function<void()>)>& later) {
    if (const auto it = p->memory.find(picture); it != p->memory.end()) { later([old = std::move(it->second)]() mutable { old.reset(); }); p->memory.erase(it); }
}

}  // namespace vxe::gpu

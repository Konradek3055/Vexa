// Arm Accuracy Super Resolution on Vulkan: AMD's FSR 2 made lighter for the graphics of phones, open source (MIT, third_party/arm_asr). It runs on every card that has
// the few features it needs, whoever made it: Exynos, Snapdragon, MediaTek and Tensor as well as PCs.
#pragma once

#include <functional>
#include <memory>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES 1
#endif
#include "../../third_party/vulkan/vulkan_core.h"
#include "gpu.h"

namespace vxe::gpu {

struct UpscaleVk { VkImage color, depth, motion, mask, out; };        // all of them readable by shaders, before and after

class ArmUpscaler {
public:
    /** What the device has to be made with; false: it cannot. Called before the device is made. */
    static bool possible(PFN_vkGetInstanceProcAddr ask, VkInstance inst, VkPhysicalDevice phys);
    ArmUpscaler(PFN_vkGetInstanceProcAddr ask, VkInstance inst, VkPhysicalDevice phys, VkDevice dev, std::function<void(std::string)> say, bool phone);
    ~ArmUpscaler();
    bool run(const Upscale& d, const UpscaleVk& r, VkCommandBuffer cmd, const std::function<void(std::function<void()>)>& later);
    /** The picture goes away. */
    void forget(uint32_t picture, const std::function<void(std::function<void()>)>& later);
    bool works() const;

private:
    struct Impl;
    std::shared_ptr<Impl> p;
};

}  // namespace vxe::gpu

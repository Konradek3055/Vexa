// Vulkan: Android, Linux, and Windows by choice. Needs 1.1 and no extensions besides the swapchain, so it runs on phones since about 2018.
// The loader is opened at run time: a program with this file also starts where Vulkan is missing.
#include "gpu.h"

#define VK_NO_PROTOTYPES
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include "../../third_party/vulkan/vulkan_core.h"
#ifdef _WIN32
#include "../../third_party/vulkan/vulkan_win32.h"
#elif defined(__ANDROID__)
#include "../../third_party/vulkan/vulkan_android.h"
#endif

#include "upscale_vulkan.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <stdexcept>

namespace vxe::gpu {
namespace {

#define VK_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceLayerProperties) X(vkEnumerateInstanceExtensionProperties)
#define VK_INSTANCE(X) X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceFeatures) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceFormatProperties) X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceProperties2) X(vkCreateDevice) X(vkGetDeviceProcAddr)
#define VK_SURFACE(X) X(vkDestroySurfaceKHR) X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define VK_DEVICE(X) X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences) \
    X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkResetCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
    X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) \
    X(vkCreateRenderPass) X(vkDestroyRenderPass) X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCreateShaderModule) X(vkDestroyShaderModule) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) \
    X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkDestroyPipelineCache) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) \
    X(vkAllocateDescriptorSets) X(vkFreeDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateQueryPool) X(vkDestroyQueryPool) X(vkGetQueryPoolResults) \
    X(vkCmdPipelineBarrier) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) X(vkCmdBindIndexBuffer) X(vkCmdDraw) X(vkCmdDrawIndexed) \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdCopyBuffer) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp)
#define VK_SWAP(X) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR)

#define VK_RAYS(X) X(vkCreateAccelerationStructureKHR) X(vkDestroyAccelerationStructureKHR) X(vkGetAccelerationStructureBuildSizesKHR) X(vkCmdBuildAccelerationStructuresKHR) X(vkGetAccelerationStructureDeviceAddressKHR) X(vkGetBufferDeviceAddressKHR)

#define X(f) PFN_##f f = nullptr;
struct Fn { PFN_vkGetInstanceProcAddr gipa = nullptr; VK_GLOBAL(X) VK_INSTANCE(X) VK_SURFACE(X) VK_DEVICE(X) VK_SWAP(X) VK_RAYS(X) };
#undef X

[[noreturn]] void die(const std::string& what) { throw std::runtime_error(what); }
void check(VkResult r, const char* what) { if (r != VK_SUCCESS) die(std::string(what) + " failed (" + std::to_string((int)r) + ")"); }

VkFormat vkFormat(Format f) {
    static const VkFormat t[] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32,
        VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC1_RGBA_SRGB_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC3_SRGB_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK, VK_FORMAT_BC7_UNORM_BLOCK, VK_FORMAT_BC7_SRGB_BLOCK,
        VK_FORMAT_ASTC_4x4_UNORM_BLOCK, VK_FORMAT_ASTC_4x4_SRGB_BLOCK};
    static_assert(sizeof t / sizeof *t == (size_t)Format::Count);
    return t[(int)f];
}

enum class Use : uint8_t { None, Read, Color, Depth, DepthRead, Source, Dest, Present };
struct UseInfo { VkImageLayout layout; VkAccessFlags access; VkPipelineStageFlags stage; };
UseInfo info(Use u) {
    constexpr VkPipelineStageFlags shaders = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, z = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    switch (u) {
        case Use::Read: return {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, shaders};
        case Use::Color: return {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        case Use::Depth: return {VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, z};
        case Use::DepthRead: return {VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT, z | shaders};
        case Use::Source: return {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
        case Use::Dest: return {VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
        case Use::Present: return {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT};
        default: return {VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
    }
}

/** Memory comes in blocks; a resource gets a piece of one. */
struct Block { VkDeviceMemory mem = VK_NULL_HANDLE; VkDeviceSize size = 0; uint32_t type = 0; bool images = false; char* map = nullptr; std::map<VkDeviceSize, VkDeviceSize> free; };
struct Piece { Block* block = nullptr; VkDeviceSize at = 0, size = 0; char* ptr() const { return block && block->map ? block->map + at : nullptr; } };

struct Tex : Texture {
    VkImage image = VK_NULL_HANDLE;
    Piece mem;
    std::vector<Use> state;                                 // of every mip of every layer
    std::map<uint32_t, VkImageView> views;                  // by mip, layer and purpose
    bool swap = false;
    Use& at(int mip, int layer) { return state[(size_t)(layer * d.mips + mip)]; }
};
struct Buf : Buffer { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceSize offset = 0; Piece mem; };
struct Pipe : Pipeline { PipeDesc d; VkPipeline p = VK_NULL_HANDLE; };
struct VkSetX : Set { VkDescriptorSet set = VK_NULL_HANDLE; VkDescriptorPool pool = VK_NULL_HANDLE; };

struct Shape : RayShape { VkAccelerationStructureKHR as = VK_NULL_HANDLE; VkBuffer buffer = VK_NULL_HANDLE; Piece mem; VkDeviceAddress address = 0; };
/** Room for the scene of the rays in one frame. */
struct RayRoom { VkAccelerationStructureKHR as = VK_NULL_HANDLE; VkBuffer buffer = VK_NULL_HANDLE, scratch = VK_NULL_HANDLE; Piece mem, scratchMem; VkDeviceSize size = 0, scratchSize = 0; VkDescriptorSet set = VK_NULL_HANDLE; VkDescriptorPool pool = VK_NULL_HANDLE; };

/** Memory of one frame for constants and dynamic buffers. */
struct Chunk { VkBuffer buffer = VK_NULL_HANDLE; Piece mem; VkDeviceSize size = 0, used = 0; VkDescriptorSet constants = VK_NULL_HANDLE; };
constexpr VkDeviceSize CONST_RANGE = 16384;

struct Frame {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE, up = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquired = VK_NULL_HANDLE;
    VkQueryPool queries = VK_NULL_HANDLE;
    std::vector<std::string> names;
    bool pending = false, uploading = false;
    std::vector<Chunk> chunks;
    size_t chunk = 0;
    std::vector<std::function<void()>> trash;
    std::vector<RayRoom> rays;
    size_t raysUsed = 0;
};
constexpr int FRAMES = 2, QUERIES = 128;

class VulkanDevice final : public Device {
public:
    Fn f;
    void* lib = nullptr;
    VkInstance inst = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceMemoryProperties memProps{};
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    Window window;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swap = VK_NULL_HANDLE;
    std::vector<Tex*> swapTex;
    std::vector<VkSemaphore> swapDone;
    uint32_t swapIndex = 0;
    bool swapStale = false, vsyncOn = true;
    Frame frames[FRAMES];
    int cur = 0;
    std::vector<std::unique_ptr<Block>> blocks;
    VkSampler samplers[6]{};
    VkDescriptorSetLayout layouts[4]{};
    VkDescriptorSet raySet = VK_NULL_HANDLE;                // the scene of the rays that passes see now
    VkPipelineLayout layout = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> pools;
    std::map<std::string, VkRenderPass> passes;
    struct Fb { VkFramebuffer fb; std::vector<Texture*> uses; };
    std::map<std::vector<uint64_t>, Fb> framebuffers;
    VkPipelineCache cache = VK_NULL_HANDLE;
    std::vector<Texture*> textures;
    std::vector<Buf*> buffers;
    VkRenderPass curPass = VK_NULL_HANDLE;
    bool recording = false, inPass = false;
    uint32_t offsets[3] = {0, 0, 0};
    size_t constIn[3] = {SIZE_MAX, SIZE_MAX, SIZE_MAX};       // the chunk each of them is in
    bool constDirty = true;
    int passH = 0, queryCount = 0;

    Api api() const override { return Api::Vulkan; }

    template <class T> void load(T& fn, const char* name, bool device, bool need = true) {
        fn = (T)(device ? (PFN_vkVoidFunction)f.vkGetDeviceProcAddr(dev, name) : f.gipa(inst, name));
        if (!fn && need) die(std::string("the driver has no ") + name);
    }

    explicit VulkanDevice(const Options& o) {
        window = o.window;
        kept = o.cache;
#ifdef _WIN32
        lib = (void*)LoadLibraryA("vulkan-1.dll");
        if (lib) f.gipa = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress((HMODULE)lib, "vkGetInstanceProcAddr");
#else
        lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (lib) f.gipa = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#endif
        if (!f.gipa) die("no Vulkan driver");
#define X(n) load(f.n, #n, false);
        VK_GLOBAL(X)
        const bool windowed = (bool)window.surface || window.native;
        std::vector<const char*> ext = window.extensions, layersOn;
        if (windowed && ext.empty()) {
            ext.push_back("VK_KHR_surface");
#ifdef _WIN32
            ext.push_back("VK_KHR_win32_surface");
#elif defined(__ANDROID__)
            ext.push_back("VK_KHR_android_surface");
#endif
        }
        if (o.debug) {
            uint32_t n = 0;
            f.vkEnumerateInstanceLayerProperties(&n, nullptr);
            std::vector<VkLayerProperties> l(n);
            f.vkEnumerateInstanceLayerProperties(&n, l.data());
            for (auto& x : l) if (!strcmp(x.layerName, "VK_LAYER_KHRONOS_validation")) { layersOn.push_back("VK_LAYER_KHRONOS_validation"); ext.push_back("VK_EXT_debug_utils"); }
            if (layersOn.empty()) messages.push_back("the Vulkan validation layer is not installed");
        }
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "VX Engine", 1, "VX Engine", 1, VK_API_VERSION_1_1};
        VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &app, (uint32_t)layersOn.size(), layersOn.data(), (uint32_t)ext.size(), ext.data()};
        check(f.vkCreateInstance(&ici, nullptr, &inst), "vkCreateInstance");
        VK_INSTANCE(X)
        if (windowed) { VK_SURFACE(X) }
#undef X
        if (!layersOn.empty()) {
            PFN_vkCreateDebugUtilsMessengerEXT make = nullptr;
            load(make, "vkCreateDebugUtilsMessengerEXT", false, false);
            VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
            mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
            mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
            mi.pUserData = this;
            mi.pfnUserCallback = [](VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void* u) -> VkBool32 {
                auto& m = ((VulkanDevice*)u)->messages;
                if (m.size() < 200) m.push_back(d->pMessage);
                return VK_FALSE;
            };
            if (make) make(inst, &mi, nullptr, &messenger);
        }
        if (windowed) makeSurface();
        pickDevice(o.software);
        makeDevice(windowed);
        makeFixed();
        const uint32_t one = 0xFFFFFFFF;
        dummy = texture({1, 1, Format::RGBA8, 1, 1, SAMPLED, false, "white"}, &one);
        if (windowed) makeSwapchain();
    }

    void makeSurface() {
        if (window.surface) { surface = (VkSurfaceKHR)window.surface(inst); if (!surface) die("the window has no Vulkan surface"); return; }
#ifdef _WIN32
        PFN_vkCreateWin32SurfaceKHR make = nullptr;
        load(make, "vkCreateWin32SurfaceKHR", false);
        VkWin32SurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, GetModuleHandleW(nullptr), (HWND)window.native};
        check(make(inst, &ci, nullptr, &surface), "vkCreateWin32SurfaceKHR");
#elif defined(__ANDROID__)
        PFN_vkCreateAndroidSurfaceKHR make = nullptr;
        load(make, "vkCreateAndroidSurfaceKHR", false);
        VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, nullptr, 0, (ANativeWindow*)window.native};
        check(make(inst, &ci, nullptr, &surface), "vkCreateAndroidSurfaceKHR");
#else
        die("give Window::surface");
#endif
    }

    void pickDevice(bool software) {
        uint32_t n = 0;
        f.vkEnumeratePhysicalDevices(inst, &n, nullptr);
        std::vector<VkPhysicalDevice> all(n);
        f.vkEnumeratePhysicalDevices(inst, &n, all.data());
        int best = -1;
        for (VkPhysicalDevice p : all) {
            VkPhysicalDeviceProperties pr;
            f.vkGetPhysicalDeviceProperties(p, &pr);
            if (pr.apiVersion < VK_API_VERSION_1_1) continue;
            uint32_t q = 0;
            f.vkGetPhysicalDeviceQueueFamilyProperties(p, &q, nullptr);
            std::vector<VkQueueFamilyProperties> fam(q);
            f.vkGetPhysicalDeviceQueueFamilyProperties(p, &q, fam.data());
            int found = -1;
            for (uint32_t i = 0; i < q && found < 0; i++) {
                VkBool32 ok = VK_TRUE;
                if (surface) f.vkGetPhysicalDeviceSurfaceSupportKHR(p, i, surface, &ok);
                if ((fam[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && ok) found = (int)i;
            }
            if (found < 0) continue;
            const bool cpu = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
            const int score = software ? (cpu ? 9 : 1) : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3 : cpu ? 1 : 2;
            if (score > best) { best = score; phys = p; family = (uint32_t)found; props = pr; }
        }
        if (!phys) die("no graphics device with Vulkan 1.1");
    }

    void makeDevice(bool windowed) {
        f.vkGetPhysicalDeviceMemoryProperties(phys, &memProps);
        VkPhysicalDeviceFeatures have{}, want{};
        f.vkGetPhysicalDeviceFeatures(phys, &have);
        want.samplerAnisotropy = have.samplerAnisotropy;
        want.depthClamp = have.depthClamp;
        want.independentBlend = have.independentBlend;
        want.textureCompressionBC = have.textureCompressionBC;
        want.textureCompressionASTC_LDR = have.textureCompressionASTC_LDR;
        cap.device = props.deviceName;
        cap.software = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
        cap.bc = have.textureCompressionBC;
        cap.astc = have.textureCompressionASTC_LDR;
        cap.depthClamp = have.depthClamp;
        for (uint32_t i = 0; i < memProps.memoryHeapCount; i++) if (memProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) cap.memory = std::max(cap.memory, (size_t)memProps.memoryHeaps[i].size);
        cap.maxTexture = (int)props.limits.maxImageDimension2D;
        { const auto n = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts & props.limits.sampledImageColorSampleCounts; cap.maxSamples = n & VK_SAMPLE_COUNT_8_BIT ? 8 : 4; }
        cap.maxAnisotropy = have.samplerAnisotropy ? std::min(16.0f, props.limits.maxSamplerAnisotropy) : 1;
        const float prio = 1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &prio};
        std::vector<const char*> ext;
        if (windowed) ext.push_back("VK_KHR_swapchain");
        // rays: all of these or none
        uint32_t n = 0;
        f.vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> have2(n);
        f.vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, have2.data());
        const char* need[] = {"VK_KHR_ray_query", "VK_KHR_acceleration_structure", "VK_KHR_deferred_host_operations", "VK_KHR_buffer_device_address", "VK_EXT_descriptor_indexing", "VK_KHR_spirv_1_4", "VK_KHR_shader_float_controls"};
        size_t found = 0;
        for (const char* x : need) for (auto& e : have2) if (!strcmp(e.extensionName, x)) { found++; break; }
        VkPhysicalDeviceBufferDeviceAddressFeatures fa{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
        VkPhysicalDeviceAccelerationStructureFeaturesKHR fs{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &fa};
        VkPhysicalDeviceRayQueryFeaturesKHR fq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR, &fs};
        if (found == std::size(need)) {
            VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &fq, {}};
            f.vkGetPhysicalDeviceFeatures2(phys, &f2);
            cap.rayQuery = fa.bufferDeviceAddress && fs.accelerationStructure && fq.rayQuery;
        }
        if (cap.rayQuery) {
            ext.insert(ext.end(), std::begin(need), std::end(need));
            fa = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, nullptr, VK_TRUE};
            fs = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &fa, VK_TRUE};
            fq = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR, &fs, VK_TRUE};
        }
        // Arm's upscaler counts with half numbers
        VkPhysicalDeviceShaderSubgroupExtendedTypesFeatures groups{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_EXTENDED_TYPES_FEATURES, cap.rayQuery ? &fq : nullptr, VK_TRUE};
        VkPhysicalDeviceShaderFloat16Int8Features half{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES, &groups, VK_TRUE};
        canScale = ArmUpscaler::possible(f.gipa, inst, phys);
        if (canScale) {
            for (const char* x : {"VK_KHR_spirv_1_4", "VK_KHR_shader_float_controls", "VK_KHR_shader_float16_int8", "VK_KHR_shader_subgroup_extended_types"}) if (std::none_of(ext.begin(), ext.end(), [&](const char* e) { return !strcmp(e, x); })) ext.push_back(x);
            want.shaderInt16 = want.fragmentStoresAndAtomics = want.shaderStorageImageExtendedFormats = VK_TRUE;
        }
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, canScale ? (void*)&half : cap.rayQuery ? &fq : nullptr, 0, 1, &q, 0, nullptr, (uint32_t)ext.size(), ext.data(), &want};
        VkResult made = f.vkCreateDevice(phys, &ci, nullptr, &dev);
        if (made != VK_SUCCESS && (canScale || cap.rayQuery)) {
            // a driver that names what it then refuses: without rays and without the upscaler of Arm
            canScale = cap.rayQuery = false;
            VkPhysicalDeviceFeatures plain{};
            plain.samplerAnisotropy = have.samplerAnisotropy; plain.depthClamp = have.depthClamp; plain.independentBlend = have.independentBlend;
            plain.textureCompressionBC = have.textureCompressionBC; plain.textureCompressionASTC_LDR = have.textureCompressionASTC_LDR;
            const char* only[] = {"VK_KHR_swapchain"};
            ci.pNext = nullptr; ci.enabledExtensionCount = windowed ? 1u : 0u; ci.ppEnabledExtensionNames = only; ci.pEnabledFeatures = &plain;
            made = f.vkCreateDevice(phys, &ci, nullptr, &dev);
            messages.push_back("The driver refused rays and upscaling");
        }
        check(made, "vkCreateDevice");
#define X(n) load(f.n, #n, true);
        VK_DEVICE(X)
        if (windowed) { VK_SWAP(X) }
        if (cap.rayQuery) { VK_RAYS(X) }
#undef X
        f.vkGetDeviceQueue(dev, family, 0, &queue);
    }

    bool canScale = false;
    std::unique_ptr<ArmUpscaler> scaler;
    ArmUpscaler* arm() {
        if (!canScale) return nullptr;
#ifdef __ANDROID__
        const bool phone = true;
#else
        const bool phone = false;
#endif
        if (!scaler) scaler = std::make_unique<ArmUpscaler>(f.gipa, inst, phys, dev, [this](std::string t) { messages.push_back(std::move(t)); }, phone);
        return scaler->works() ? scaler.get() : nullptr;
    }
    bool can(Upscaler u) override { return u == Upscaler::Own || u == Upscaler::GSR || (u == Upscaler::FSR && arm()); }
    std::string name(Upscaler u) override { return u == Upscaler::FSR && arm() ? "Arm ASR (FSR 2)" : ""; }
    bool upscale(Upscaler u, const Upscale& d) override {
        if (u != Upscaler::FSR || !arm()) return false;
        Frame& fr = frames[cur];
        for (Texture* t : {d.color, d.depth, d.motion, d.mask, d.out}) barrier(fr.cmd, (Tex*)t, t->d.format == Format::D32F ? Use::DepthRead : Use::Read);
        const bool timed = fr.queries && queryCount + 2 <= QUERIES;
        if (timed) { fr.names.push_back("upscaling"); f.vkCmdWriteTimestamp(fr.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, fr.queries, (uint32_t)queryCount); }
        const auto im = [](Texture* t) { return ((Tex*)t)->image; };
        const bool ok = scaler->run(d, {im(d.color), im(d.depth), im(d.motion), im(d.mask), im(d.out)}, fr.cmd, [this](std::function<void()> fn) { later(std::move(fn)); });
        if (timed) { f.vkCmdWriteTimestamp(fr.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, fr.queries, (uint32_t)queryCount + 1); queryCount += 2; }
        return ok;
    }

    void makeFixed() {
        // samplers: see common.hlsl
        for (int i = 0; i < 6; i++) {
            VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            const bool point = i == 2, clamp = i == 1 || i == 2 || i >= 3;
            s.magFilter = s.minFilter = point ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            s.mipmapMode = point ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
            s.addressModeU = s.addressModeV = s.addressModeW = i == 4 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER : clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
            s.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
            s.maxLod = VK_LOD_CLAMP_NONE;
            if (i == 0 && cap.maxAnisotropy > 1) { s.anisotropyEnable = VK_TRUE; s.maxAnisotropy = std::min(16.0f, cap.maxAnisotropy); }
            if (i == 3) { s.compareEnable = VK_TRUE; s.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; }
            if (i == 5) { s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT; s.magFilter = s.minFilter = VK_FILTER_NEAREST; }
            check(f.vkCreateSampler(dev, &s, nullptr, &samplers[i]), "vkCreateSampler");
        }
        const VkShaderStageFlags both = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        std::vector<VkDescriptorSetLayoutBinding> b;
        for (uint32_t i = 0; i < 3; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, both, nullptr});
        for (uint32_t i = 0; i < 6; i++) b.push_back({16 + i, VK_DESCRIPTOR_TYPE_SAMPLER, 1, both, &samplers[i]});
        makeLayout(0, b);
        b.clear();
        for (uint32_t i = 0; i < (uint32_t)PASS_VIEWS; i++) b.push_back({i, i < (uint32_t)PASS_TEX ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, both, nullptr});
        makeLayout(1, b);
        b.clear();
        for (uint32_t i = 0; i < (uint32_t)MAT_VIEWS; i++) b.push_back({(uint32_t)PASS_VIEWS + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, both, nullptr});
        makeLayout(2, b);
        if (cap.rayQuery) {
            b = {{0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr}, {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
            makeLayout(3, b);
        }
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, cap.rayQuery ? 4u : 3u, layouts, 0, nullptr};
        check(f.vkCreatePipelineLayout(dev, &pl, nullptr, &layout), "vkCreatePipelineLayout");
        VkPipelineCacheCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        // what the driver made the last time, when it is the same driver and card
        struct Head { uint32_t size, version, vendor, device; uint8_t id[VK_UUID_SIZE]; } head;
        VkPhysicalDeviceProperties own;
        f.vkGetPhysicalDeviceProperties(phys, &own);
        if (kept.size() > sizeof head) {
            memcpy(&head, kept.data(), sizeof head);
            if (head.size >= sizeof head && head.version == 1 && head.vendor == own.vendorID && head.device == own.deviceID && !memcmp(head.id, own.pipelineCacheUUID, VK_UUID_SIZE)) { pc.initialDataSize = kept.size(); pc.pInitialData = kept.data(); }
        }
        if (f.vkCreatePipelineCache(dev, &pc, nullptr, &cache) != VK_SUCCESS) { pc.initialDataSize = 0; pc.pInitialData = nullptr; f.vkCreatePipelineCache(dev, &pc, nullptr, &cache); }
        kept.clear();
        for (Frame& fr : frames) {
            VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, family};
            check(f.vkCreateCommandPool(dev, &cp, nullptr, &fr.pool), "vkCreateCommandPool");
            VkCommandBuffer c[2];
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, fr.pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2};
            check(f.vkAllocateCommandBuffers(dev, &ai, c), "vkAllocateCommandBuffers");
            fr.cmd = c[0]; fr.up = c[1];
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            check(f.vkCreateFence(dev, &fi, nullptr, &fr.fence), "vkCreateFence");
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            check(f.vkCreateSemaphore(dev, &si, nullptr, &fr.acquired), "vkCreateSemaphore");
            if (props.limits.timestampComputeAndGraphics) {
                VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, QUERIES, 0};
                f.vkCreateQueryPool(dev, &qi, nullptr, &fr.queries);
            }
        }
    }
    void makeLayout(int i, const std::vector<VkDescriptorSetLayoutBinding>& b) {
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, (uint32_t)b.size(), b.data()};
        check(f.vkCreateDescriptorSetLayout(dev, &ci, nullptr, &layouts[i]), "vkCreateDescriptorSetLayout");
    }

    // ---- memory
    Piece allocate(const VkMemoryRequirements& r, VkMemoryPropertyFlags want, bool image) {
        int type = -1;
        for (int pass = 0; pass < 2 && type < 0; pass++)
            for (uint32_t i = 0; i < memProps.memoryTypeCount && type < 0; i++) {
                const VkMemoryPropertyFlags p = memProps.memoryTypes[i].propertyFlags, w = pass ? want & ~(VkMemoryPropertyFlags)(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT) : want;
                if ((r.memoryTypeBits >> i & 1) && (p & w) == w) type = (int)i;
            }
        if (type < 0) die("no fitting graphics memory");
        for (auto& b : blocks) if (b->type == (uint32_t)type && b->images == image) if (Piece p = carve(*b, r); p.block) return p;
        auto b = std::make_unique<Block>();
        b->size = std::max<VkDeviceSize>(r.size, r.size > (16u << 20) ? r.size : image ? 64u << 20 : 16u << 20);
        b->type = (uint32_t)type;
        b->images = image;
        const VkMemoryAllocateFlagsInfo address{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, nullptr, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, cap.rayQuery && !image ? &address : nullptr, b->size, (uint32_t)type};
        VkResult e = f.vkAllocateMemory(dev, &ai, nullptr, &b->mem);
        if (e != VK_SUCCESS && b->size > r.size) { b->size = ai.allocationSize = r.size; e = f.vkAllocateMemory(dev, &ai, nullptr, &b->mem); }
        check(e, "graphics memory: vkAllocateMemory");
        if (memProps.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) check(f.vkMapMemory(dev, b->mem, 0, VK_WHOLE_SIZE, 0, (void**)&b->map), "vkMapMemory");
        b->free[0] = b->size;
        blocks.push_back(std::move(b));
        return carve(*blocks.back(), r);
    }
    static Piece carve(Block& b, const VkMemoryRequirements& r) {
        for (auto it = b.free.begin(); it != b.free.end(); ++it) {
            const VkDeviceSize at = (it->first + r.alignment - 1) / r.alignment * r.alignment, end = it->first + it->second;
            if (at + r.size > end) continue;
            const VkDeviceSize start = it->first;
            b.free.erase(it);
            if (at > start) b.free[start] = at - start;
            if (at + r.size < end) b.free[at + r.size] = end - at - r.size;
            return {&b, at, r.size};
        }
        return {};
    }
    void release(Piece p) {
        if (!p.block) return;
        auto& fr = p.block->free;
        auto it = fr.emplace(p.at, p.size).first;
        if (auto n = std::next(it); n != fr.end() && it->first + it->second == n->first) { it->second += n->second; fr.erase(n); }
        if (it != fr.begin()) if (auto q = std::prev(it); q->first + q->second == it->first) { q->second += it->second; fr.erase(it); }
        if (fr.size() == 1 && fr.begin()->second == p.block->size && p.block->size > (16u << 20) && !p.block->images)
            for (auto b = blocks.begin(); b != blocks.end(); ++b) if (b->get() == p.block) { f.vkFreeMemory(dev, (*b)->mem, nullptr); blocks.erase(b); return; }
    }
    void later(std::function<void()> fn) { frames[cur].trash.push_back(std::move(fn)); }

    /** Buffers that the shapes of the rays are made from. */
    VkBufferUsageFlags rayUse() const { return cap.rayQuery ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0; }
    VkBuffer rawBuffer(VkDeviceSize size, VkBufferUsageFlags use, VkMemoryPropertyFlags mem, Piece& piece) {
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, size, use, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
        VkBuffer b;
        check(f.vkCreateBuffer(dev, &ci, nullptr, &b), "vkCreateBuffer");
        VkMemoryRequirements r;
        f.vkGetBufferMemoryRequirements(dev, b, &r);
        piece = allocate(r, mem, false);
        check(f.vkBindBufferMemory(dev, b, piece.block->mem, piece.at), "vkBindBufferMemory");
        return b;
    }

    VkCommandBuffer uploads() {
        Frame& fr = frames[cur];
        if (!fr.uploading) {
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
            check(f.vkBeginCommandBuffer(fr.up, &bi), "vkBeginCommandBuffer");
            fr.uploading = true;
        }
        return fr.up;
    }
    /** Memory of this frame that the CPU writes and the GPU reads. */
    Chunk& room(VkDeviceSize size, VkDeviceSize align, VkDeviceSize& at) {
        Frame& fr = frames[cur];
        for (; fr.chunk < fr.chunks.size(); fr.chunk++) {
            Chunk& c = fr.chunks[fr.chunk];
            at = (c.used + align - 1) / align * align;
            if (at + size + CONST_RANGE <= c.size) { c.used = at + size; return c; }
        }
        Chunk c;
        c.size = std::max<VkDeviceSize>(4u << 20, size + CONST_RANGE);
        c.buffer = rawBuffer(c.size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | rayUse(),
                             VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, c.mem);
        VkDescriptorPool pool;
        c.constants = allocSet(0, pool);
        VkDescriptorBufferInfo bi[3];
        VkWriteDescriptorSet w[3];
        for (uint32_t i = 0; i < 3; i++) {
            bi[i] = {c.buffer, 0, CONST_RANGE};
            w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, c.constants, i, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &bi[i], nullptr};
        }
        f.vkUpdateDescriptorSets(dev, 3, w, 0, nullptr);
        c.used = size;
        at = 0;
        fr.chunks.push_back(c);
        fr.chunk = fr.chunks.size() - 1;
        return fr.chunks.back();
    }

    // ---- rays
    VkDeviceAddress addressOf(VkBuffer b) { const VkBufferDeviceAddressInfo i{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, nullptr, b}; return f.vkGetBufferDeviceAddressKHR(dev, &i); }
    void rayBarrier(VkCommandBuffer c, VkPipelineStageFlags from, VkAccessFlags wrote, VkPipelineStageFlags to, VkAccessFlags reads) {
        const VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, wrote, reads};
        f.vkCmdPipelineBarrier(c, from, to, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    static constexpr VkDeviceSize SCRATCH = 256;            // no card wants more alignment
    VkAccelerationStructureKHR makeRays(VkBuffer b, VkDeviceSize size, VkAccelerationStructureTypeKHR type) {
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR, nullptr, 0, b, 0, size, type, 0};
        VkAccelerationStructureKHR as;
        check(f.vkCreateAccelerationStructureKHR(dev, &ci, nullptr, &as), "vkCreateAccelerationStructureKHR");
        return as;
    }
    RayShape* rayShape(Buffer* v, int count, Buffer* index, int indices) override {
        if (!cap.rayQuery || !v || !index || indices < 3 || v->dynamic) return nullptr;
        VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR, nullptr, VK_GEOMETRY_TYPE_TRIANGLES_KHR, {}, 0};
        auto& t = g.geometry.triangles;
        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        t.vertexData.deviceAddress = addressOf(((Buf*)v)->buffer);
        t.vertexStride = v->stride;
        t.maxVertex = (uint32_t)count - 1;
        t.indexType = VK_INDEX_TYPE_UINT32;
        t.indexData.deviceAddress = addressOf(((Buf*)index)->buffer);
        VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR, nullptr, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR};
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        const uint32_t tris = (uint32_t)indices / 3;
        VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        f.vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &tris, &sz);
        auto* s = new Shape;
        s->buffer = rawBuffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s->mem);
        s->as = makeRays(s->buffer, sz.accelerationStructureSize, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR);
        const VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, nullptr, s->as};
        s->address = f.vkGetAccelerationStructureDeviceAddressKHR(dev, &ai);
        Piece mem;
        const VkBuffer scratch = rawBuffer(sz.buildScratchSize + SCRATCH, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mem);
        later([this, scratch, mem] { f.vkDestroyBuffer(dev, scratch, nullptr); release(mem); });
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.dstAccelerationStructure = s->as;
        bi.scratchData.deviceAddress = (addressOf(scratch) + SCRATCH - 1) / SCRATCH * SCRATCH;
        const VkAccelerationStructureBuildRangeInfoKHR r{tris, 0, 0, 0};
        const VkAccelerationStructureBuildRangeInfoKHR* rp = &r;
        const VkCommandBuffer c = uploads();
        rayBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_SHADER_READ_BIT);
        f.vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &rp);
        return s;
    }
    void destroy(RayShape* r) override {
        if (!r) return;
        auto* s = (Shape*)r;
        later([this, s] { f.vkDestroyAccelerationStructureKHR(dev, s->as, nullptr); f.vkDestroyBuffer(dev, s->buffer, nullptr); release(s->mem); delete s; });
    }
    void rayScene(const std::vector<RayThing>& things, Buffer* t1, Buffer* t2) override {
        if (!cap.rayQuery) return;
        std::vector<VkAccelerationStructureInstanceKHR> all;
        all.reserve(things.size());
        for (const RayThing& t : things) {
            if (!t.shape) continue;
            VkAccelerationStructureInstanceKHR i{};
            memcpy(i.transform.matrix, t.row, 48);
            i.instanceCustomIndex = t.id & 0xFFFFFF;
            i.mask = t.mask;
            i.flags = (VkGeometryInstanceFlagsKHR)(VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR | (t.opaque ? VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR));
            i.accelerationStructureReference = ((Shape*)t.shape)->address;
            all.push_back(i);
        }
        VkDeviceSize at = 0;
        const VkDeviceSize bytes = std::max<size_t>(1, all.size()) * sizeof(VkAccelerationStructureInstanceKHR);
        Chunk& ch = room(bytes, 16, at);
        if (!all.empty()) memcpy(ch.mem.ptr() + at, all.data(), all.size() * sizeof all[0]);
        VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR, nullptr, VK_GEOMETRY_TYPE_INSTANCES_KHR, {}, 0};
        g.geometry.instances = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR, nullptr, VK_FALSE, {}};
        g.geometry.instances.data.deviceAddress = addressOf(ch.buffer) + at;
        VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR, nullptr, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR};
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        const auto count = (uint32_t)all.size();
        VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        f.vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &count, &sz);
        Frame& fr = frames[cur];
        if (fr.raysUsed == fr.rays.size()) { fr.rays.emplace_back(); fr.rays.back().set = allocSet(3, fr.rays.back().pool); }
        RayRoom& r = fr.rays[fr.raysUsed++];                                    // the card is done with the last use of this one
        if (r.size < sz.accelerationStructureSize || r.scratchSize < sz.buildScratchSize) {
            dropRays(r);
            r.size = sz.accelerationStructureSize * 3 / 2;
            r.scratchSize = sz.buildScratchSize * 3 / 2;
            r.buffer = rawBuffer(r.size, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, r.mem);
            r.scratch = rawBuffer(r.scratchSize + SCRATCH, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, r.scratchMem);
            r.as = makeRays(r.buffer, r.size, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR);
        }
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.dstAccelerationStructure = r.as;
        bi.scratchData.deviceAddress = (addressOf(r.scratch) + SCRATCH - 1) / SCRATCH * SCRATCH;
        const VkAccelerationStructureBuildRangeInfoKHR range{count, 0, 0, 0};
        const VkAccelerationStructureBuildRangeInfoKHR* rp = &range;
        const VkCommandBuffer c = uploads();
        rayBarrier(c, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        f.vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &rp);
        rayBarrier(c, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        const VkWriteDescriptorSetAccelerationStructureKHR wa{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR, nullptr, 1, &r.as};
        const auto *b1 = (Buf*)t1, *b2 = (Buf*)t2;
        const VkDescriptorBufferInfo i1{b1->buffer, b1->offset, b1->size}, i2{b2->buffer, b2->offset, b2->size};
        const VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, &wa, r.set, 0, 0, 1, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, nullptr, nullptr, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, r.set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &i1, nullptr}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, r.set, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &i2, nullptr}};
        f.vkUpdateDescriptorSets(dev, 3, w, 0, nullptr);
        raySet = r.set;
    }
    void dropRays(RayRoom& r) {
        if (r.as) { f.vkDestroyAccelerationStructureKHR(dev, r.as, nullptr); f.vkDestroyBuffer(dev, r.buffer, nullptr); f.vkDestroyBuffer(dev, r.scratch, nullptr); release(r.mem); release(r.scratchMem); }
        r.as = VK_NULL_HANDLE;
    }

    void barrier(VkCommandBuffer c, Tex* t, int mip, int mips, int layer, int layers, Use to) {
        std::vector<VkImageMemoryBarrier> all;
        VkPipelineStageFlags src = 0, dst = 0;
        for (int l = layer; l < layer + layers; l++)
            for (int m = mip; m < mip + mips; m++) {
                const Use from = t->at(m, l);
                if (from == to && (to == Use::Read || to == Use::DepthRead || to == Use::Source)) continue;
                const UseInfo a = info(from), b = info(to);
                // neighbouring mips with the same change go into one barrier
                if (!all.empty() && all.back().oldLayout == a.layout && all.back().subresourceRange.baseArrayLayer == (uint32_t)l && all.back().subresourceRange.baseMipLevel + all.back().subresourceRange.levelCount == (uint32_t)m) all.back().subresourceRange.levelCount++;
                else all.push_back({VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, a.access, b.access, a.layout, b.layout, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, t->image,
                                    {(VkImageAspectFlags)(t->d.format == Format::D32F ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), (uint32_t)m, 1, (uint32_t)l, 1}});
                src |= t->swap && from == Use::None ? (VkPipelineStageFlags)VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT : a.stage;
                dst |= b.stage;
                t->at(m, l) = to;
            }
        if (!all.empty()) f.vkCmdPipelineBarrier(c, src, dst, 0, 0, nullptr, 0, nullptr, (uint32_t)all.size(), all.data());
    }
    void barrier(VkCommandBuffer c, Tex* t, Use to) { barrier(c, t, 0, t->d.mips, 0, t->d.layers, to); }

    // ---- resources
    Texture* texture(const TexDesc& d, const void* data) override {
        auto* t = new Tex;
        t->d = d;
        t->id = nextId++;
        t->state.assign((size_t)(d.mips * d.layers), Use::None);
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.flags = d.cube ? (VkImageCreateFlags)VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = vkFormat(d.format);
        ci.extent = {(uint32_t)d.w, (uint32_t)d.h, 1};
        ci.mipLevels = (uint32_t)d.mips;
        ci.arrayLayers = (uint32_t)d.layers;
        ci.samples = (VkSampleCountFlagBits)d.samples;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (d.use & SAMPLED) ci.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (d.use & TARGET) ci.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if ((d.use & WRITTEN) && canScale) ci.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        if (d.use & DEPTH) ci.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        check(f.vkCreateImage(dev, &ci, nullptr, &t->image), "vkCreateImage");
        VkMemoryRequirements r;
        f.vkGetImageMemoryRequirements(dev, t->image, &r);
        t->mem = allocate(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
        check(f.vkBindImageMemory(dev, t->image, t->mem.block->mem, t->mem.at), "vkBindImageMemory");
        textures.push_back(t);
        if (data) {
            const char* p = (const char*)data;
            const FormatInfo fi = formatInfo(d.format);
            for (int l = 0; l < d.layers; l++)
                for (int m = 0; m < d.mips; m++) {
                    const int w = std::max(1, d.w >> m), h = std::max(1, d.h >> m);
                    const size_t size = (size_t)((w + fi.block - 1) / fi.block) * (size_t)((h + fi.block - 1) / fi.block) * fi.bytes;
                    copyIn(t, m, l, 0, 0, w, h, p, size);
                    p += size;
                }
        }
        if (d.use & SAMPLED && !(d.use & (TARGET | DEPTH))) barrier(uploads(), t, Use::Read);
        return t;
    }
    void copyIn(Tex* t, int mip, int layer, int x, int y, int w, int h, const void* data, size_t size) {
        VkDeviceSize at;
        Chunk& c = room(size, 256, at);
        memcpy(c.mem.ptr() + at, data, size);
        const VkBuffer from = c.buffer;
        VkCommandBuffer up = uploads();
        barrier(up, t, mip, 1, layer, 1, Use::Dest);
        VkBufferImageCopy r{at, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)mip, (uint32_t)layer, 1}, {x, y, 0}, {(uint32_t)w, (uint32_t)h, 1}};
        f.vkCmdCopyBufferToImage(up, from, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    }
    void update(Texture* t, int mip, int layer, int x, int y, int w, int h, const void* data) override {
        const FormatInfo fi = formatInfo(t->d.format);
        copyIn((Tex*)t, mip, layer, x, y, w, h, data, (size_t)((w + fi.block - 1) / fi.block) * (size_t)((h + fi.block - 1) / fi.block) * fi.bytes);
        barrier(uploads(), (Tex*)t, mip, 1, layer, 1, Use::Read);
    }
    Buffer* buffer(BufUse use, size_t size, uint32_t stride, const void* data, bool dynamic) override {
        auto* b = new Buf;
        b->use = use; b->size = size; b->stride = stride; b->dynamic = dynamic; b->id = nextId++;
        buffers.push_back(b);
        if (dynamic) { if (data) update(b, data, size); return b; }
        const VkBufferUsageFlags u = (use == BufUse::Storage ? 0 : rayUse()) | (use == BufUse::Vertex ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT : use == BufUse::Index ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        b->buffer = rawBuffer(std::max<size_t>(size, 16), u | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, b->mem);
        if (data) {
            VkDeviceSize at;
            Chunk& c = room(size, 16, at);
            memcpy(c.mem.ptr() + at, data, size);
            VkBufferCopy r{at, 0, size};
            VkCommandBuffer up = uploads();
            f.vkCmdCopyBuffer(up, c.buffer, b->buffer, 1, &r);
            VkBufferMemoryBarrier mb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, b->buffer, 0, VK_WHOLE_SIZE};
            f.vkCmdPipelineBarrier(up, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 1, &mb, 0, nullptr);
        }
        return b;
    }
    void update(Buffer* bb, const void* data, size_t size) override {
        auto* b = (Buf*)bb;
        if (!b->dynamic) die("update() of a buffer that is not dynamic");
        VkDeviceSize at;
        Chunk& c = room(std::max<size_t>(size, 16), 256, at);
        if (size) memcpy(c.mem.ptr() + at, data, size);
        b->buffer = c.buffer; b->offset = at; b->size = std::max<size_t>(size, 16); b->version++;
    }
    void fill(Buffer* bb, size_t to, const void* data, size_t size) override {
        auto* b = (Buf*)bb;
        if (b->dynamic || to + size > b->size) die("fill() outside of a buffer");
        if (!size) return;
        VkDeviceSize at;
        Chunk& c = room(size, 16, at);
        memcpy(c.mem.ptr() + at, data, size);
        VkBufferCopy r{at, to, size};
        VkCommandBuffer up = uploads();
        f.vkCmdCopyBuffer(up, c.buffer, b->buffer, 1, &r);
        VkBufferMemoryBarrier mb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, b->buffer, 0, VK_WHOLE_SIZE};
        f.vkCmdPipelineBarrier(up, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 1, &mb, 0, nullptr);
    }
    void destroy(Texture* tt) override {
        if (!tt) return;
        auto* t = (Tex*)tt;
        forget(t, nullptr);
        if (scaler && (t->d.use & WRITTEN)) scaler->forget(t->id, [this](std::function<void()> fn) { later(std::move(fn)); });
        for (auto it = framebuffers.begin(); it != framebuffers.end();)
            if (std::find(it->second.uses.begin(), it->second.uses.end(), tt) != it->second.uses.end()) { later([this, fb = it->second.fb] { f.vkDestroyFramebuffer(dev, fb, nullptr); }); it = framebuffers.erase(it); }
            else ++it;
        textures.erase(std::remove(textures.begin(), textures.end(), tt), textures.end());
        later([this, t] { freeTex(t); });
    }
    void freeTex(Tex* t) {
        for (auto& v : t->views) f.vkDestroyImageView(dev, v.second, nullptr);
        if (!t->swap) { f.vkDestroyImage(dev, t->image, nullptr); release(t->mem); }
        delete t;
    }
    void destroy(Buffer* bb) override {
        if (!bb) return;
        auto* b = (Buf*)bb;
        forget(nullptr, b);
        buffers.erase(std::remove(buffers.begin(), buffers.end(), b), buffers.end());
        later([this, b] { if (!b->dynamic) { f.vkDestroyBuffer(dev, b->buffer, nullptr); release(b->mem); } delete b; });
    }

    enum { SHADER_VIEW = 0, TARGET_VIEW = 1 };
    VkImageView view(Tex* t, int mip, int layer, int purpose) {
        const uint32_t k = (uint32_t)(mip + 1) | (uint32_t)(layer + 1) << 8 | (uint32_t)purpose << 20;
        auto it = t->views.find(k);
        if (it != t->views.end()) return it->second;
        VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        ci.image = t->image;
        ci.viewType = purpose == TARGET_VIEW || layer >= 0 ? VK_IMAGE_VIEW_TYPE_2D : t->d.cube ? VK_IMAGE_VIEW_TYPE_CUBE : t->d.layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        ci.format = vkFormat(t->d.format);
        ci.subresourceRange = {(VkImageAspectFlags)(t->d.format == Format::D32F ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), (uint32_t)std::max(0, mip), mip < 0 ? VK_REMAINING_MIP_LEVELS : 1u, (uint32_t)std::max(0, layer), layer < 0 && purpose == SHADER_VIEW ? VK_REMAINING_ARRAY_LAYERS : 1u};
        VkImageView v;
        check(f.vkCreateImageView(dev, &ci, nullptr, &v), "vkCreateImageView");
        return t->views[k] = v;
    }

    VkDescriptorSet allocSet(int which, VkDescriptorPool& from) {
        VkDescriptorSet s;
        for (size_t i = pools.size(); i-- > 0;) {
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pools[i], 1, &layouts[which]};
            if (f.vkAllocateDescriptorSets(dev, &ai, &s) == VK_SUCCESS) { from = pools[i]; return s; }
        }
        VkDescriptorPoolSize ps[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 64}, {VK_DESCRIPTOR_TYPE_SAMPLER, 128}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 256 * PASS_TEX}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 256 * PASS_BUF}, {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 16}};
        VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 256, cap.rayQuery ? 5u : 4u, ps};
        VkDescriptorPool p;
        check(f.vkCreateDescriptorPool(dev, &ci, nullptr, &p), "vkCreateDescriptorPool");
        pools.push_back(p);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, p, 1, &layouts[which]};
        check(f.vkAllocateDescriptorSets(dev, &ai, &s), "vkAllocateDescriptorSets");
        from = p;
        return s;
    }
    Buffer* emptyBuf = nullptr;
    Set* makeSet(int slot, const std::vector<View>& views) override {
        if (!emptyBuf) { const uint32_t z[64]{}; emptyBuf = buffer(BufUse::Storage, sizeof z, 16, z, false); }
        auto* s = new VkSetX;
        s->set = allocSet(slot + 1, s->pool);
        const int n = slot ? MAT_VIEWS : PASS_VIEWS, first = slot ? PASS_VIEWS : 0;
        std::vector<VkDescriptorImageInfo> im((size_t)n);
        std::vector<VkDescriptorBufferInfo> bu((size_t)n);
        std::vector<VkWriteDescriptorSet> w;
        for (int i = 0; i < n; i++) {
            const View v = i < (int)views.size() ? views[(size_t)i] : View();
            const bool isBuf = !slot && i >= PASS_TEX;
            VkWriteDescriptorSet x{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s->set, (uint32_t)(first + i), 0, 1, isBuf ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nullptr, nullptr, nullptr};
            if (isBuf) {
                auto* b = (Buf*)(v.buf ? v.buf : emptyBuf);
                bu[(size_t)i] = {b->buffer ? b->buffer : ((Buf*)emptyBuf)->buffer, b->buffer ? b->offset : 0, b->buffer ? b->size : VK_WHOLE_SIZE};
                x.pBufferInfo = &bu[(size_t)i];
            } else {
                auto* t = (Tex*)(v.tex ? v.tex : dummy);
                im[(size_t)i] = {VK_NULL_HANDLE, view(t, v.tex ? v.mip : -1, v.tex ? v.layer : -1, SHADER_VIEW), t->d.format == Format::D32F ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                x.pImageInfo = &im[(size_t)i];
            }
            w.push_back(x);
        }
        f.vkUpdateDescriptorSets(dev, (uint32_t)w.size(), w.data(), 0, nullptr);
        return s;
    }
    void dropSet(Set* s) override { auto* v = (VkSetX*)s; later([this, v] { f.vkFreeDescriptorSets(dev, v->pool, 1, &v->set); delete v; }); }

    // ---- pipelines
    std::vector<uint8_t> kept;
    std::vector<uint8_t> compiled() override {
        size_t n = 0;
        if (!cache || f.vkGetPipelineCacheData(dev, cache, &n, nullptr) != VK_SUCCESS || n > (256u << 20)) return {};
        std::vector<uint8_t> b(n);
        if (f.vkGetPipelineCacheData(dev, cache, &n, b.data()) != VK_SUCCESS) return {};
        b.resize(n);
        return b;
    }
    std::mutex passLock;
    VkRenderPass renderPass(const std::vector<Format>& color, Format depth, const PassDesc* d, int samples) {
        const std::lock_guard<std::mutex> hold(passLock);
        std::string k;
        for (size_t i = 0; i < color.size(); i++) { k += (char)color[i]; k += (char)(d ? (int)d->color[i].load * 2 + d->color[i].store : 0); }
        const auto count = (VkSampleCountFlagBits)samples;
        k += '|'; k += (char)samples; k += (char)depth; k += (char)(d && depth != Format::None ? (int)d->depth.load * 4 + d->depth.store * 2 + d->depthReadOnly : 0);
        auto it = passes.find(k);
        if (it != passes.end()) return it->second;
        std::vector<VkAttachmentDescription> a;
        std::vector<VkAttachmentReference> refs;
        auto op = [](Load l) { return l == Load::Keep ? VK_ATTACHMENT_LOAD_OP_LOAD : l == Load::Clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE; };
        for (size_t i = 0; i < color.size(); i++) {
            refs.push_back({(uint32_t)a.size(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
            a.push_back({0, vkFormat(color[i]), count, d ? op(d->color[i].load) : VK_ATTACHMENT_LOAD_OP_DONT_CARE, !d || d->color[i].store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE,
                         VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
        }
        const VkImageLayout dl = d && d->depthReadOnly ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference dr{(uint32_t)a.size(), dl};
        if (depth != Format::None)
            a.push_back({0, vkFormat(depth), count, d ? op(d->depth.load) : VK_ATTACHMENT_LOAD_OP_DONT_CARE, !d || d->depth.store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE,
                         VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, dl, dl});
        VkSubpassDescription sp{};
        sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sp.colorAttachmentCount = (uint32_t)refs.size();
        sp.pColorAttachments = refs.data();
        sp.pDepthStencilAttachment = depth != Format::None ? &dr : nullptr;
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, (uint32_t)a.size(), a.data(), 1, &sp, 0, nullptr};
        VkRenderPass rp;
        check(f.vkCreateRenderPass(dev, &ci, nullptr, &rp), "vkCreateRenderPass");
        return passes[k] = rp;
    }

    VkShaderModule module(const char* name) {
        const ShaderCode* s = findShader(name);
        if (!s || !s->spirvSize) die(std::string("no shader ") + name);
        std::vector<uint32_t> code(s->spirvSize / 4);
        memcpy(code.data(), s->spirv, s->spirvSize);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, s->spirvSize, code.data()};
        VkShaderModule m;
        check(f.vkCreateShaderModule(dev, &ci, nullptr, &m), "vkCreateShaderModule");
        return m;
    }

    std::unique_ptr<Pipeline> build(const PipeDesc& d) override {
        VkPipelineShaderStageCreateInfo st[2];
        st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, module(d.vs), "main", nullptr};
        const bool ps = d.ps && *d.ps;
        if (ps) st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, module(d.ps), "main", nullptr};
        std::vector<VkVertexInputBindingDescription> vb;
        std::vector<VkVertexInputAttributeDescription> va;
        if (d.layout == Layout::Mesh || d.layout == Layout::MeshSkin) {
            vb.push_back({0, 32, VK_VERTEX_INPUT_RATE_VERTEX});
            va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32G32_SFLOAT, 24}};
            if (d.layout == Layout::MeshSkin) { vb.push_back({1, 32, VK_VERTEX_INPUT_RATE_VERTEX}); va.push_back({3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0}); va.push_back({4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16}); }
        } else if (d.layout == Layout::Flat) { vb.push_back({0, 20, VK_VERTEX_INPUT_RATE_VERTEX}); va = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 8}, {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16}}; }
        else if (d.layout == Layout::Line) { vb.push_back({0, 28, VK_VERTEX_INPUT_RATE_VERTEX}); va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12}}; }
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, (uint32_t)vb.size(), vb.data(), (uint32_t)va.size(), va.data()};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, d.topology == Topology::Lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.depthClampEnable = d.clampDepth && cap.depthClamp;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = d.cull == Cull::Back ? VK_CULL_MODE_BACK_BIT : d.cull == Cull::Front ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.depthBiasEnable = d.bias != 0 || d.slopeBias != 0;
        rs.depthBiasConstantFactor = d.bias;
        rs.depthBiasSlopeFactor = d.slopeBias;
        rs.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, (VkSampleCountFlagBits)d.samples, VK_FALSE, 0, nullptr, VK_FALSE, VK_FALSE};
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        static const VkCompareOp cmp[] = {VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_LESS, VK_COMPARE_OP_LESS_OR_EQUAL};
        ds.depthTestEnable = d.depth != Format::None && (d.cmp != Cmp::Always || d.depthWrite);
        ds.depthWriteEnable = d.depthWrite;
        ds.depthCompareOp = cmp[(int)d.cmp];
        VkPipelineColorBlendAttachmentState ba{};
        ba.colorWriteMask = 15;
        if (d.blend != Blend::Off) {
            ba.blendEnable = VK_TRUE;
            const bool keep = d.blend == Blend::KeepAlpha || d.blend == Blend::KeepPremultiplied;
            ba.srcColorBlendFactor = d.blend == Blend::Alpha || d.blend == Blend::KeepAlpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
            ba.dstColorBlendFactor = d.blend == Blend::Add ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            ba.srcAlphaBlendFactor = keep ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
            ba.dstAlphaBlendFactor = keep || d.blend == Blend::Add ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }
        std::vector<VkPipelineColorBlendAttachmentState> bas(d.color.size(), ba);
        VkPipelineColorBlendStateCreateInfo bl{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, (uint32_t)bas.size(), bas.data(), {0, 0, 0, 0}};
        const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn};
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = ps ? 2 : 1;
        ci.pStages = st;
        ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp; ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &bl; ci.pDynamicState = &dy;
        ci.layout = layout;
        ci.renderPass = renderPass(d.color, d.depth, nullptr, d.samples);
        auto p = std::make_unique<Pipe>();
        p->d = d;
        check(f.vkCreateGraphicsPipelines(dev, cache, 1, &ci, nullptr, &p->p), "vkCreateGraphicsPipelines");
        f.vkDestroyShaderModule(dev, st[0].module, nullptr);
        if (ps) f.vkDestroyShaderModule(dev, st[1].module, nullptr);
        return p;
    }

    // ---- the frame
    bool aside = false;                 // this frame is not for the window
    bool ahead = false;                 // the picture of the window is there already
    bool acquire() {
        const VkResult r = f.vkAcquireNextImageKHR(dev, swap, UINT64_MAX, frames[cur].acquired, VK_NULL_HANDLE, &swapIndex);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) { swapStale = true; return false; }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) check(r, "vkAcquireNextImageKHR");
        return true;
    }
    void ready() override { if (!windowless && surface && swap && !swapStale && !ahead) ahead = acquire(); }
    bool begin(bool forWindow) override {
        if (windowless) return false;
        aside = !forWindow;
        if (surface && !aside) {
            if (swapStale || !swap) makeSwapchain();
            if (!swap) return false;
            if (!ahead && !acquire()) return false;
            ahead = false;
            for (Use& u : swapTex[swapIndex]->state) u = Use::None;
        }
        Frame& fr = frames[cur];
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        check(f.vkBeginCommandBuffer(fr.cmd, &bi), "vkBeginCommandBuffer");
        queryCount = 0;
        fr.names.clear();
        if (fr.queries) f.vkCmdResetQueryPool(fr.cmd, fr.queries, 0, QUERIES);
        recording = true;
        constDirty = true;
        for (auto& c : constIn) c = SIZE_MAX;
        return true;
    }
    void pass(const PassDesc& d) override {
        Frame& fr = frames[cur];
        auto isTarget = [&](const Texture* t, int m, int l) {
            for (auto& c : d.color) if (c.tex == t && c.mip == m && c.layer == l) return true;
            return d.depth.tex == t && d.depth.mip == m && d.depth.layer == l;
        };
        for (Texture* t : d.reads) {
            auto* x = (Tex*)t;
            const Use u = t->d.format == Format::D32F ? Use::DepthRead : Use::Read;
            for (int l = 0; l < t->d.layers; l++)
                for (int m = 0; m < t->d.mips; m++) if (!isTarget(t, m, l)) barrier(fr.cmd, x, m, 1, l, 1, u);
        }
        std::vector<Format> color;
        std::vector<uint64_t> key;
        std::vector<VkImageView> att;
        std::vector<VkClearValue> clear;
        std::vector<Texture*> uses;
        int w = 0, h = 0;
        for (auto& c : d.color) {
            auto* t = (Tex*)c.tex;
            barrier(fr.cmd, t, c.mip, 1, c.layer, 1, Use::Color);
            color.push_back(t->d.format);
            att.push_back(view(t, c.mip, c.layer, TARGET_VIEW));
            VkClearValue cv{};
            memcpy(cv.color.float32, c.clear, 16);
            clear.push_back(cv);
            uses.push_back(t);
            w = std::max(1, t->d.w >> c.mip); h = std::max(1, t->d.h >> c.mip);
        }
        if (d.depth.tex) {
            auto* t = (Tex*)d.depth.tex;
            barrier(fr.cmd, t, d.depth.mip, 1, d.depth.layer, 1, d.depthReadOnly ? Use::DepthRead : Use::Depth);
            att.push_back(view(t, d.depth.mip, d.depth.layer, TARGET_VIEW));
            VkClearValue cv{};
            cv.depthStencil = {d.depth.clear[0], 0};
            clear.push_back(cv);
            uses.push_back(t);
            w = std::max(1, t->d.w >> d.depth.mip); h = std::max(1, t->d.h >> d.depth.mip);
        }
        const VkRenderPass rp = renderPass(color, d.depth.tex ? d.depth.tex->d.format : Format::None, &d, d.depth.tex ? d.depth.tex->d.samples : d.color[0].tex->d.samples);
        key.push_back((uint64_t)rp);
        for (VkImageView v : att) key.push_back((uint64_t)v);
        auto it = framebuffers.find(key);
        if (it == framebuffers.end()) {
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, rp, (uint32_t)att.size(), att.data(), (uint32_t)w, (uint32_t)h, 1};
            Fb fb{VK_NULL_HANDLE, uses};
            check(f.vkCreateFramebuffer(dev, &ci, nullptr, &fb.fb), "vkCreateFramebuffer");
            it = framebuffers.emplace(key, fb).first;
        }
        if (fr.queries && queryCount + 2 <= QUERIES) { fr.names.push_back(d.name); f.vkCmdWriteTimestamp(fr.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, fr.queries, (uint32_t)queryCount); }
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rp, it->second.fb, {{0, 0}, {(uint32_t)w, (uint32_t)h}}, (uint32_t)clear.size(), clear.data()};
        f.vkCmdBeginRenderPass(fr.cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        inPass = true;
        if (raySet) f.vkCmdBindDescriptorSets(fr.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 3, 1, &raySet, 0, nullptr);
        passH = h;
        viewport(0, 0, w, h);
        scissor(0, 0, w, h);
    }
    void viewport(int x, int y, int w, int h) override {
        const VkViewport v{(float)x, (float)(y + h), (float)w, -(float)h, 0, 1};       // y up, as in Direct3D
        f.vkCmdSetViewport(frames[cur].cmd, 0, 1, &v);
    }
    void scissor(int x, int y, int w, int h) override {
        const VkRect2D r{{std::max(0, x), std::max(0, y)}, {(uint32_t)std::max(0, w + std::min(0, x)), (uint32_t)std::max(0, h + std::min(0, y))}};
        f.vkCmdSetScissor(frames[cur].cmd, 0, 1, &r);
    }
    void bind(Pipeline* p) override { f.vkCmdBindPipeline(frames[cur].cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ((Pipe*)p)->p); }
    void bind(Set* s) override { f.vkCmdBindDescriptorSets(frames[cur].cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, (uint32_t)s->slot + 1, 1, &((VkSetX*)s)->set, 0, nullptr); }
    std::vector<char> constCopy[3];
    void constants(int slot, const void* data, size_t size) override {
        constCopy[slot].assign((const char*)data, (const char*)data + size);
        write(slot);
    }
    void write(int slot) {
        VkDeviceSize at;
        Chunk* c = &room(constCopy[slot].size(), std::max<VkDeviceSize>(props.limits.minUniformBufferOffsetAlignment, 16), at);
        memcpy(c->mem.ptr() + at, constCopy[slot].data(), constCopy[slot].size());
        offsets[slot] = (uint32_t)at;
        constIn[slot] = frames[cur].chunk;
        constDirty = true;
    }
    void flushConstants() {
        if (!constDirty) return;
        // all three live in one buffer: those left behind in an older one are written again
        for (int i = 0; i < 3; i++) if (constCopy[i].empty()) { constCopy[i].assign(16, 0); write(i); }
        for (int i = 0; i < 3; i++) if (constIn[i] != frames[cur].chunk) { write(i); i = -1; }
        f.vkCmdBindDescriptorSets(frames[cur].cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &frames[cur].chunks[frames[cur].chunk].constants, 3, offsets);
        constDirty = false;
    }
    void vertices(Buffer* b, int stream, size_t offset) override { const VkDeviceSize o = ((Buf*)b)->offset + offset; f.vkCmdBindVertexBuffers(frames[cur].cmd, (uint32_t)stream, 1, &((Buf*)b)->buffer, &o); }
    void indices(Buffer* b, bool wide, size_t offset) override { f.vkCmdBindIndexBuffer(frames[cur].cmd, ((Buf*)b)->buffer, ((Buf*)b)->offset + offset, wide ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16); }
    void draw(int count, int first, int instances) override { flushConstants(); f.vkCmdDraw(frames[cur].cmd, (uint32_t)count, (uint32_t)instances, (uint32_t)first, 0); }
    void drawIndexed(int count, int first, int base, int instances) override { flushConstants(); f.vkCmdDrawIndexed(frames[cur].cmd, (uint32_t)count, (uint32_t)instances, (uint32_t)first, base, 0); }
    void endPass() override {
        Frame& fr = frames[cur];
        f.vkCmdEndRenderPass(fr.cmd);
        inPass = false;
        if (fr.queries && queryCount + 2 <= QUERIES) { f.vkCmdWriteTimestamp(fr.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, fr.queries, (uint32_t)queryCount + 1); queryCount += 2; }
    }
    void submit(bool frame) {
        Frame& fr = frames[cur];
        std::vector<VkCommandBuffer> c;
        if (fr.uploading) { check(f.vkEndCommandBuffer(fr.up), "vkEndCommandBuffer"); c.push_back(fr.up); fr.uploading = false; }
        if (frame) { check(f.vkEndCommandBuffer(fr.cmd), "vkEndCommandBuffer"); c.push_back(fr.cmd); }
        const VkPipelineStageFlags at = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = (uint32_t)c.size();
        si.pCommandBuffers = c.data();
        if (frame && swap && !aside) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &fr.acquired; si.pWaitDstStageMask = &at; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &swapDone[swapIndex]; }
        check(f.vkQueueSubmit(queue, 1, &si, fr.fence), "vkQueueSubmit");
        fr.pending = true;
    }
    /** The next slot becomes free: waits for its last work and cleans up after it. */
    void advance() {
        cur = (cur + 1) % FRAMES;
        Frame& fr = frames[cur];
        if (fr.pending) {
            check(f.vkWaitForFences(dev, 1, &fr.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
            f.vkResetFences(dev, 1, &fr.fence);
            fr.pending = false;
            if (fr.queries && !fr.names.empty()) {
                std::vector<uint64_t> t(fr.names.size() * 2);
                if (f.vkGetQueryPoolResults(dev, fr.queries, 0, (uint32_t)t.size(), t.size() * 8, t.data(), 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                    passTimes.clear();
                    for (size_t i = 0; i < fr.names.size(); i++) passTimes.push_back({fr.names[i], (float)((double)(t[i * 2 + 1] - t[i * 2]) * props.limits.timestampPeriod * 1e-6)});
                }
            }
        }
        f.vkResetCommandPool(dev, fr.pool, 0);
        for (auto& fn : fr.trash) fn();
        fr.trash.clear();
        for (Chunk& c : fr.chunks) c.used = 0;
        fr.chunk = 0;
        fr.raysUsed = 0;
        raySet = VK_NULL_HANDLE;
    }
    void end(bool vsync) override {
        if (swap && !aside) barrier(frames[cur].cmd, swapTex[swapIndex], Use::Present);
        recording = false;
        submit(true);
        if (swap && !aside) {
            VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &swapDone[swapIndex], 1, &swap, &swapIndex, nullptr};
            const VkResult r = f.vkQueuePresentKHR(queue, &pi);
            if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR || (r == VK_SUBOPTIMAL_KHR && !rotated) || vsync != vsyncOn) swapStale = true;
            else if (r != VK_SUBOPTIMAL_KHR) check(r, "vkQueuePresentKHR");
            vsyncOn = vsync;
        }
        frameNo++;
        trimSets();
        advance();
    }

    // ---- window
    bool windowless = false, rotated = false;
    void dropViews() {
        for (Tex* t : swapTex) { forget(t, nullptr); for (auto it = framebuffers.begin(); it != framebuffers.end();) if (std::find(it->second.uses.begin(), it->second.uses.end(), t) != it->second.uses.end()) { f.vkDestroyFramebuffer(dev, it->second.fb, nullptr); it = framebuffers.erase(it); } else ++it; freeTex(t); }
        swapTex.clear();
        for (VkSemaphore s : swapDone) f.vkDestroySemaphore(dev, s, nullptr);
        swapDone.clear();
    }
    void dropSwapchain() {
        dropViews();
        if (swap) f.vkDestroySwapchainKHR(dev, swap, nullptr);
        swap = VK_NULL_HANDLE;
    }
    void attach(void* native, int w, int h) override {
        f.vkDeviceWaitIdle(dev);
        dropSwapchain();
        if (surface) f.vkDestroySurfaceKHR(inst, surface, nullptr);
        surface = VK_NULL_HANDLE;
        window.native = native; window.w = w; window.h = h;
        windowless = !native;
        swapStale = true;
        if (native) makeSurface();
    }
    void makeSwapchain() {
        f.vkDeviceWaitIdle(dev);
        swapStale = false;
        if (ahead) {                                             // a picture that will never be drawn: its semaphore would stay set
            ahead = false;
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            f.vkDestroySemaphore(dev, frames[cur].acquired, nullptr);
            check(f.vkCreateSemaphore(dev, &si, nullptr, &frames[cur].acquired), "vkCreateSemaphore");
        }
        VkSurfaceCapabilitiesKHR sc;
        const VkResult cr = f.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surface, &sc);
        if (cr == VK_ERROR_SURFACE_LOST_KHR) { dropSwapchain(); swapStale = true; return; }      // a new window will come
        check(cr, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        rotated = sc.currentTransform != VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;                   // Android calls every such picture suboptimal, always
        VkExtent2D e = sc.currentExtent;
        if (e.width == UINT32_MAX) e = {std::clamp((uint32_t)window.w, sc.minImageExtent.width, sc.maxImageExtent.width), std::clamp((uint32_t)window.h, sc.minImageExtent.height, sc.maxImageExtent.height)};
        dropViews();
        const VkSwapchainKHR old = swap;
        swap = VK_NULL_HANDLE;
        if (!e.width || !e.height) { if (old) f.vkDestroySwapchainKHR(dev, old, nullptr); return; }
        uint32_t n = 0;
        f.vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> fm(n);
        f.vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &n, fm.data());
        VkSurfaceFormatKHR pick = fm.at(0);
        for (auto& x : fm) if (x.format == VK_FORMAT_B8G8R8A8_UNORM || x.format == VK_FORMAT_R8G8B8A8_UNORM) { pick = x; break; }
        f.vkGetPhysicalDeviceSurfacePresentModesKHR(phys, surface, &n, nullptr);
        std::vector<VkPresentModeKHR> pm(n);
        f.vkGetPhysicalDeviceSurfacePresentModesKHR(phys, surface, &n, pm.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        if (!vsyncOn) for (VkPresentModeKHR m : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) if (mode == VK_PRESENT_MODE_FIFO_KHR && std::find(pm.begin(), pm.end(), m) != pm.end()) mode = m;
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface;
        ci.minImageCount = std::max(sc.minImageCount + 1, 3u);
        if (sc.maxImageCount) ci.minImageCount = std::min(ci.minImageCount, sc.maxImageCount);
        ci.imageFormat = pick.format;
        ci.imageColorSpace = pick.colorSpace;
        ci.imageExtent = e;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (sc.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        ci.preTransform = sc.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : sc.currentTransform;
        ci.compositeAlpha = sc.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        ci.presentMode = mode;
        ci.clipped = VK_TRUE;
        ci.oldSwapchain = old;
        const VkResult r = f.vkCreateSwapchainKHR(dev, &ci, nullptr, &swap);
        if (old) f.vkDestroySwapchainKHR(dev, old, nullptr);
        check(r, "vkCreateSwapchainKHR");
        f.vkGetSwapchainImagesKHR(dev, swap, &n, nullptr);
        std::vector<VkImage> im(n);
        f.vkGetSwapchainImagesKHR(dev, swap, &n, im.data());
        for (VkImage i : im) {
            auto* t = new Tex;
            t->d = {(int)e.width, (int)e.height, pick.format == VK_FORMAT_B8G8R8A8_UNORM ? Format::BGRA8 : Format::RGBA8, 1, 1, TARGET, false, "window"};
            t->image = i;
            t->swap = true;
            t->state = {Use::None};
            t->id = nextId++;
            swapTex.push_back(t);
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VkSemaphore s;
            check(f.vkCreateSemaphore(dev, &si, nullptr, &s), "vkCreateSemaphore");
            swapDone.push_back(s);
        }
    }
    Texture* backbuffer() override { return swap ? swapTex[swapIndex] : nullptr; }
    void resize(int w, int h) override { if (w != window.w || h != window.h) { window.w = w; window.h = h; swapStale = true; } }
    void wait() override {
        if (frames[cur].uploading) { submit(false); advance(); }
        f.vkDeviceWaitIdle(dev);
    }
    bool read(Texture* tt, std::vector<uint8_t>& out) override {
        auto* t = (Tex*)tt;
        const size_t size = (size_t)t->d.w * (size_t)t->d.h * formatInfo(t->d.format).bytes;
        Piece mem;
        const VkBuffer b = rawBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, mem);
        VkCommandBuffer c = uploads();
        const Use before = t->at(0, 0);
        barrier(c, t, 0, 1, 0, 1, Use::Source);
        VkBufferImageCopy r{0, 0, 0, {(VkImageAspectFlags)(t->d.format == Format::D32F ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 0, 1}, {0, 0, 0}, {(uint32_t)t->d.w, (uint32_t)t->d.h, 1}};
        f.vkCmdCopyImageToBuffer(c, t->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &r);
        if (before != Use::None) barrier(c, t, 0, 1, 0, 1, before);
        wait();
        out.assign((uint8_t*)mem.ptr(), (uint8_t*)mem.ptr() + size);
        f.vkDestroyBuffer(dev, b, nullptr);
        release(mem);
        return true;
    }

    ~VulkanDevice() override {
        if (dev) {
            f.vkDeviceWaitIdle(dev);
            for (auto& s : sets) { f.vkFreeDescriptorSets(dev, ((VkSetX*)s.second)->pool, 1, &((VkSetX*)s.second)->set); delete s.second; }
            for (auto& x : framebuffers) f.vkDestroyFramebuffer(dev, x.second.fb, nullptr);
            for (Tex* t : swapTex) freeTex(t);
            for (VkSemaphore s : swapDone) f.vkDestroySemaphore(dev, s, nullptr);
            if (swap) f.vkDestroySwapchainKHR(dev, swap, nullptr);
            for (Frame& fr : frames) { for (auto& fn : fr.trash) fn(); fr.trash.clear(); }
            scaler.reset();
            for (Texture* t : textures) freeTex((Tex*)t);
            for (Buf* b : buffers) { if (!b->dynamic) f.vkDestroyBuffer(dev, b->buffer, nullptr); delete b; }
            for (Frame& fr : frames) {
                for (Chunk& c : fr.chunks) f.vkDestroyBuffer(dev, c.buffer, nullptr);
                for (RayRoom& r : fr.rays) dropRays(r);
                if (fr.queries) f.vkDestroyQueryPool(dev, fr.queries, nullptr);
                if (fr.fence) f.vkDestroyFence(dev, fr.fence, nullptr);
                if (fr.acquired) f.vkDestroySemaphore(dev, fr.acquired, nullptr);
                if (fr.pool) f.vkDestroyCommandPool(dev, fr.pool, nullptr);
            }
            for (auto& p : pipes) if (p.second) f.vkDestroyPipeline(dev, ((Pipe*)p.second.get())->p, nullptr);
            for (auto& p : passes) f.vkDestroyRenderPass(dev, p.second, nullptr);
            for (VkDescriptorPool p : pools) f.vkDestroyDescriptorPool(dev, p, nullptr);
            if (layout) f.vkDestroyPipelineLayout(dev, layout, nullptr);
            if (cache) f.vkDestroyPipelineCache(dev, cache, nullptr);
            for (auto l : layouts) if (l) f.vkDestroyDescriptorSetLayout(dev, l, nullptr);
            for (auto s : samplers) if (s) f.vkDestroySampler(dev, s, nullptr);
            for (auto& b : blocks) f.vkFreeMemory(dev, b->mem, nullptr);
            f.vkDestroyDevice(dev, nullptr);
        }
        if (messenger) { PFN_vkDestroyDebugUtilsMessengerEXT kill = nullptr; load(kill, "vkDestroyDebugUtilsMessengerEXT", false, false); if (kill) kill(inst, messenger, nullptr); }
        if (surface) f.vkDestroySurfaceKHR(inst, surface, nullptr);
        if (inst) f.vkDestroyInstance(inst, nullptr);
    }
};

}  // namespace

std::unique_ptr<Device> createVulkan(const Options& o, std::string& error) {
    try { return std::make_unique<VulkanDevice>(o); }
    catch (const std::exception& e) { error = e.what(); return nullptr; }
}

}  // namespace vxe::gpu

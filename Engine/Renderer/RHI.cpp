// Lemon 引擎 — RHI 实现（02 文档 §2，唯一触碰 Vulkan/VMA 的编译单元）
// 验证过的引导路径承自 spike-01/02；本文件新增：特性链(descriptorIndexing/hostQueryReset/
// dynamicRendering/sync2)、bindless 全局描述符集 + 实例 SSBO 槽、动态渲染（无 renderPass 对象）、
// 管线磁盘缓存、GPU 时间戳、设备丢失销毁重建。
#include "Renderer/RHI.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>
// clang 诊断屏蔽（vulkan.h/VMA 头的告警面）——MSVC 侧 #pragma clang = C4068
// 未知杂注警告（CI win 首跑 ×6），按编译器守卫（批⑦ 首编清账）
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wall"
#pragma clang diagnostic ignored "-Wextra"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wnullability-completeness"
#pragma clang diagnostic ignored "-Wunused-private-field"
#endif
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "Core/FileOps.h"
#include "Core/Process.h" // CurrentProcessId（#43：缓存 tmp 掺 pid，FileOps 同口径）
#include "Core/Log.h"

namespace lemon::rhi {

static constexpr uint32_t kFramesInFlight = 2;

static const char* VkResultName(VkResult r) {
    switch (r) {
        case VK_SUCCESS: return "SUCCESS";
        case VK_SUBOPTIMAL_KHR: return "SUBOPTIMAL";
        case VK_ERROR_OUT_OF_DATE_KHR: return "OUT_OF_DATE";
        case VK_ERROR_DEVICE_LOST: return "DEVICE_LOST";
        case VK_ERROR_INITIALIZATION_FAILED: return "INITIALIZATION_FAILED"; // 损坏缓存档
        case VK_TIMEOUT: return "TIMEOUT";
        default: return "OTHER";
    }
}
#define VK_CHECK(x)                                                               \
    do {                                                                          \
        VkResult _r = (x);                                                        \
        if (_r != VK_SUCCESS) {                                                   \
            LEMON_ASSERT(false, "Vulkan error %s(%d) at %s:%d", VkResultName(_r), \
                         (int)_r, __FILE__, __LINE__);                            \
        }                                                                         \
    } while (0)

static uint64_t HashWords(const uint32_t* w, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) {
        h ^= w[i];
        h *= 1099511628211ull;
    }
    return h;
}

static VkFormat ToVk(Format f) {
    switch (f) {
        case Format::RGBA8Unorm: return VK_FORMAT_R8G8B8A8_UNORM;
        case Format::BGRA8Unorm: return VK_FORMAT_B8G8R8A8_UNORM;
        case Format::BGRA8UnormSrgb: return VK_FORMAT_B8G8R8A8_SRGB;
        case Format::RGBA8UnormSrgb: return VK_FORMAT_R8G8B8A8_SRGB;
        case Format::RGBA16Float: return VK_FORMAT_R16G16B16A16_SFLOAT;
        default: return VK_FORMAT_UNDEFINED;
    }
}

static VkBlendFactor BlendSrcColor(BlendMode m) {
    if (m == BlendMode::Additive) return VK_BLEND_FACTOR_SRC_ALPHA;
    if (m == BlendMode::Multiply) return VK_BLEND_FACTOR_DST_COLOR;
    // Screen/Subtract 消费预乘贡献（M8 光贴图 light.frag：衰减/强度已乘进 rgb）
    if (m == BlendMode::Screen || m == BlendMode::Subtract) return VK_BLEND_FACTOR_ONE;
    return VK_BLEND_FACTOR_SRC_ALPHA;
}
static VkBlendFactor BlendDstColor(BlendMode m) {
    if (m == BlendMode::Additive) return VK_BLEND_FACTOR_ONE;
    if (m == BlendMode::Multiply) return VK_BLEND_FACTOR_ZERO;
    if (m == BlendMode::Screen) return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    if (m == BlendMode::Subtract) return VK_BLEND_FACTOR_ONE;
    return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
}
static VkBlendOp BlendColorOp(BlendMode m) {
    return m == BlendMode::Subtract ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
}

// ---------------------------------------------------------- CommandList::Impl
struct CommandList::Impl {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    void* dev = nullptr;         // Device::Impl*（定义顺序原因用 void*，仅本文件内转换）
    uint32_t frameSlot = 0;      // 时间戳槽基址 = frameSlot*2
    uint32_t imageIndex = 0;     // 当前交换链图像（BeginPass 取视图）
    rhi::Texture offscreenTarget{}; // 非空 = 当前渲染块目标为离屏 RT（EndPass 走 SHADER_READ）
};

// ------------------------------------------------------------------ 资源表 --
struct BufferRes {
    VkBuffer buf = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    void* mapped = nullptr;
    BufferDesc desc;
};
struct TextureRes {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t realMipLevels = 1;
    TextureDesc desc;
};
struct SamplerRes { VkSampler sampler = VK_NULL_HANDLE; };
struct ShaderRes { VkShaderModule module = VK_NULL_HANDLE; uint64_t hash = 0; };
struct PipelineRes { VkPipeline pipe = VK_NULL_HANDLE; PipelineDesc desc; };

// ------------------------------------------------------------------ Impl --
struct Device::Impl {
    DeviceDesc desc;
    DeviceInfo info;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties physProps{};
    uint32_t graphicsFamily = UINT32_MAX;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VmaAllocator allocator = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;

    // 交换链（单条，M1 够用）
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapExtent{};
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    PresentModePref presentPref = PresentModePref::Fifo;
    std::vector<VkImage> swapImages;
    std::vector<VkImageView> swapViews;
    std::vector<VkSemaphore> presentSemaphores; // 按交换链图像持有（spike-01 验证方案）
    SDL_Window* window = nullptr;

    // 内部桥缓存（批③a：GetInternalBridge 懒填充——见 RHI.h InternalBridge 注释）
    Device::InternalBridge bridgeCache{};
    bool bridgeFilled = false;
    uint32_t imageIndex = 0;

    // 帧同步
    struct FrameSlot {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence inFlight = VK_NULL_HANDLE;
    };
    FrameSlot slots[kFramesInFlight];
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkFence acquireFence = VK_NULL_HANDLE;
    uint64_t frameCounter = 0;

    VkCommandPool uploadPool = VK_NULL_HANDLE; // 一次性提交（staging）

    // bindless 全局集：binding0 采样图数组(64) / binding1 采样器数组(8) / binding2 实例环 SSBO 数组(kRingSsboSlots)
    VkDescriptorSetLayout bindlessLayout = VK_NULL_HANDLE;
    VkDescriptorPool bindlessPool = VK_NULL_HANDLE;
    VkDescriptorSet bindlessSet = VK_NULL_HANDLE;
    // SSBO 数组每槽各绑一个实例环（多视口合批器）：槽位一经绑定帧内不再改写——
    // M4.7-P0 教训：单槽 + UPDATE_AFTER_BIND"执行期取最新值"语义下，同帧第二个
    // 合批器改写会让首个合批器的绘制读到错误的环（overlay 通道整体消失的根因）
    uint32_t boundStorageBufferIds[kRingSsboSlots] = {};
    // #7：bindless 纹理槽记账（与 boundStorageBufferIds 对称）——DestroyTexture 时
    // 仍指向被销毁纹理的槽改写为 dummy 黑 1x1，防陈旧渲染采样已销毁 view。
    uint32_t boundTextureIds[kMaxTextureSlots] = {};
    Texture dummyTex{}; // 惰性建（走 CreateTexture/UploadTexture 全管线 = 清黑确定值）

    VkImageView DummyView() {
        if (dummyTex.IsValid()) return textures[dummyTex.id - 1].view;
        dummyTex = ownerDevice->CreateTexture({.width = 1, .height = 1,
                                               .debugName = "dummy (destroyed-slot fallback)"});
        static const uint8_t kBlack[4] = {0, 0, 0, 255};
        ownerDevice->UploadTexture(dummyTex, kBlack, sizeof kBlack);
        return textures[dummyTex.id - 1].view;
    }

    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE; // 全 M1 管线共享
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    bool pipelineCacheDirty = false;

    VkQueryPool tsPool = VK_NULL_HANDLE;
    bool timestamps = false;
    FrameTiming lastTiming{};

    // 资源表（句柄 = 下标+1）
    std::vector<BufferRes> buffers;
    std::vector<uint32_t> bufferFree;
    std::vector<TextureRes> textures;
    std::vector<uint32_t> textureFree;
    std::vector<SamplerRes> samplers;
    std::vector<uint32_t> samplerFree;
    std::vector<ShaderRes> shaders;
    std::vector<uint32_t> shaderFree;
    std::vector<PipelineRes> pipelines;
    std::vector<uint32_t> pipelineFree;
    std::unordered_map<uint64_t, uint32_t> shaderByHash;

    // 恢复回调（M9 token 化：注册返回 id，拥有者析构时按 id 反注册——裸 this 捕获
    // 的 lambda 若拥有者先于设备销毁而不摘除，设备丢失重建即 UAF）
    struct RecreateCallback {
        uint64_t id;
        const char* name;
        std::function<void(Device&)> fn;
    };
    std::vector<RecreateCallback> recreateCallbacks;
    // 设备丢失销毁前回调（review 2026-10-02 #24）：与 recreateCallbacks 同构，
    // 触发点在销毁任何句柄之前（原生对象持有者的合法释放窗口）
    std::vector<RecreateCallback> preDestroyCallbacks;
    uint64_t nextRecreateCallbackId = 1;
    bool deviceLost = false;
    // 帧外提交（ImmediateSubmit 纹理上传路径）探明的丢失（review 2026-10-09 M3）：
    // 不可就地 HandleDeviceLost——调用方（UploadTexture 等）仍持有旧 allocator 的
    // staging 资源，重建 = 跨 allocator 释放；置位后本函数族全部早退，恢复由
    // 帧循环 AcquireNextImage 头部统一驱动（与 acquire 探明同一条路）
    bool lossPending = false;

    // CommandList（Device 持有，BeginFrame 刷新指向）
    CommandList cmdList;
    CommandList::Impl cmdListImpl;

    // 调试截屏中转缓冲（惰性创建；随 buffers 表在设备丢失时一并销毁并置空）
    Buffer captureBuffer;
    Buffer texCaptureBuffer;                  // DebugRecordTextureCapture 目标（M4.7-P0 冒烟）
    uint32_t texCaptureW = 0, texCaptureH = 0;

    // ---------------------------------------------------------------- 引导
    void CreateInstance() {
        uint32_t instApi = VK_API_VERSION_1_0;
        vkEnumerateInstanceVersion(&instApi);
        instApi = std::min(instApi, (uint32_t)VK_API_VERSION_1_3);

        uint32_t extCount = 0;
        const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&extCount);
        LEMON_ASSERT(sdlExts, "SDL_Vulkan_GetInstanceExtensions failed");
        std::vector<const char*> extensions(sdlExts, sdlExts + extCount);

        bool portability = false, debugUtils = false;
        {
            uint32_t n = 0;
            vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
            std::vector<VkExtensionProperties> props(n);
            vkEnumerateInstanceExtensionProperties(nullptr, &n, props.data());
            for (auto& p : props) {
                if (!std::strcmp(p.extensionName, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
                    extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
                    portability = true;
                } else if (!std::strcmp(p.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
                    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                    debugUtils = true;
                }
            }
        }

        std::vector<const char*> layers;
        if (desc.debugLayer) {
            uint32_t n = 0;
            vkEnumerateInstanceLayerProperties(&n, nullptr);
            std::vector<VkLayerProperties> props(n);
            vkEnumerateInstanceLayerProperties(&n, props.data());
            for (auto& p : props)
                if (!std::strcmp(p.layerName, "VK_LAYER_KHRONOS_validation")) {
                    layers.push_back("VK_LAYER_KHRONOS_validation");
                    LEMON_LOG("validation layer enabled");
                }
        }

        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = desc.appName;
        app.pEngineName = "Lemon";
        app.apiVersion = instApi;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        ci.enabledExtensionCount = (uint32_t)extensions.size();
        ci.ppEnabledExtensionNames = extensions.data();
        ci.enabledLayerCount = (uint32_t)layers.size();
        ci.ppEnabledLayerNames = layers.data();
        if (portability) ci.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        VK_CHECK(vkCreateInstance(&ci, nullptr, &instance));

        if (debugUtils) {
            auto create = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
                instance, "vkCreateDebugUtilsMessengerEXT");
            if (create) {
                VkDebugUtilsMessengerCreateInfoEXT mi{
                    VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
                mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
                mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
                mi.pfnUserCallback =
                    [](VkDebugUtilsMessageSeverityFlagBitsEXT sev, VkDebugUtilsMessageTypeFlagsEXT,
                       const VkDebugUtilsMessengerCallbackDataEXT* data, void*) -> VkBool32 {
                    const char* tag = (sev & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
                                          ? "VALIDATION-ERROR"
                                          : "VALIDATION-WARN";
                    LogMsg(LogLevel::Error, "%s: %s", tag, data->pMessage);
                    return VK_FALSE;
                };
                create(instance, &mi, nullptr, &messenger);
            }
        }
    }

    void PickPhysicalAndLogical() {
        uint32_t devCount = 0;
        vkEnumeratePhysicalDevices(instance, &devCount, nullptr);
        LEMON_ASSERT(devCount > 0, "no Vulkan physical device");
        std::vector<VkPhysicalDevice> devices(devCount);
        vkEnumeratePhysicalDevices(instance, &devCount, devices.data());

        VkPhysicalDevice chosen = VK_NULL_HANDLE;
        std::vector<const char*> deviceExts;
        for (VkPhysicalDevice dev : devices) {
            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(dev, &props);
            uint32_t qCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
            std::vector<VkQueueFamilyProperties> queues(qCount);
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, queues.data());
            uint32_t family = UINT32_MAX;
            for (uint32_t f = 0; f < qCount; ++f) {
                if (!(queues[f].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(dev, f, surface, &present);
                if (present) { family = f; break; }
            }
            if (family == UINT32_MAX) continue;
            uint32_t extCount = 0;
            vkEnumerateDeviceExtensionProperties(dev, nullptr, &extCount, nullptr);
            std::vector<VkExtensionProperties> exts(extCount);
            vkEnumerateDeviceExtensionProperties(dev, nullptr, &extCount, exts.data());
            bool hasSwap = false, hasPort = false, hasDynR = false, hasSync2 = false;
            for (auto& e : exts) {
                if (!std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) hasSwap = true;
                if (!std::strcmp(e.extensionName, "VK_KHR_portability_subset")) hasPort = true;
                if (!std::strcmp(e.extensionName, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME)) hasDynR = true;
                if (!std::strcmp(e.extensionName, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME)) hasSync2 = true;
            }
            if (!hasSwap) continue;
            // F-12（2026-09-24）：下限契约 = Vulkan 1.2（descriptorIndexing/hostQueryReset
            // 为 1.2 core + legacy KHR 分支）。1.1/1.0 设备即使带 dynR/sync2 扩展，1.2
            // core 特性链也无法启用——在此明确拒绝并留可解释日志，而非走到设备创建
            // 才断言/验证层报错（02 分册口径：目标 1.3，容忍下限 1.2）。
            if (props.apiVersion < VK_API_VERSION_1_2) {
                LEMON_WARN("skip %s: Vulkan %u.%u < 1.2 floor（bindless core 特性不可用）",
                           props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
                           VK_API_VERSION_MINOR(props.apiVersion));
                continue;
            }
            bool needLegacyExt = props.apiVersion < VK_API_VERSION_1_3;
            if (needLegacyExt && (!hasDynR || !hasSync2)) continue; // 动态渲染是 M1 硬前提
            VkPhysicalDeviceProperties cur{};
            if (chosen) vkGetPhysicalDeviceProperties(chosen, &cur);
            bool candDisc = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
            bool curDisc = chosen && cur.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
            if (!chosen || (candDisc && !curDisc)) {
                chosen = dev;
                graphicsFamily = family;
                deviceExts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
                if (hasPort) deviceExts.push_back("VK_KHR_portability_subset");
                if (needLegacyExt) {
                    deviceExts.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
                    deviceExts.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
                }
            }
        }
        LEMON_ASSERT(chosen, "no physical device with graphics+present+swapchain+dynamicRendering");
        physical = chosen;
        vkGetPhysicalDeviceProperties(physical, &physProps);

        // --- 特性校验（bindless + 时间戳池重置 + 动态渲染是 M1 硬前提）---
        VkPhysicalDeviceVulkan12Features sup12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 sup2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        if (physProps.apiVersion < VK_API_VERSION_1_3) {
            VkPhysicalDeviceSynchronization2Features supSync2{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
            VkPhysicalDeviceDynamicRenderingFeatures supDyn{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
            sup2.pNext = &supSync2;
            supSync2.pNext = &supDyn;
            supDyn.pNext = &sup12;
            vkGetPhysicalDeviceFeatures2(physical, &sup2);
            LEMON_ASSERT(supSync2.synchronization2, "device lacks synchronization2");
            LEMON_ASSERT(supDyn.dynamicRendering, "device lacks dynamicRendering");
        } else {
            VkPhysicalDeviceVulkan13Features sup13{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
            sup2.pNext = &sup13;
            sup13.pNext = &sup12;
            vkGetPhysicalDeviceFeatures2(physical, &sup2);
            LEMON_ASSERT(sup13.dynamicRendering && sup13.synchronization2,
                         "device lacks dynamicRendering/synchronization2");
        }
        LEMON_ASSERT(sup12.descriptorIndexing && sup12.descriptorBindingPartiallyBound &&
                         sup12.descriptorBindingSampledImageUpdateAfterBind &&
                         sup12.descriptorBindingStorageBufferUpdateAfterBind &&
                         sup12.shaderSampledImageArrayNonUniformIndexing,
                     "device lacks descriptorIndexing subset (bindless; nonuniform sampled "
                     "array = M8 批③ SpriteMask 蒙版按实例取页前提)");
        LEMON_ASSERT(sup12.hostQueryReset, "device lacks hostQueryReset (timestamps)");

        float prio = 1.0f;
        VkDeviceQueueCreateInfo queueCI{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueCI.queueFamilyIndex = graphicsFamily;
        queueCI.queueCount = 1;
        queueCI.pQueuePriorities = &prio;

        VkPhysicalDeviceVulkan12Features want12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        want12.descriptorIndexing = VK_TRUE;
        want12.descriptorBindingPartiallyBound = VK_TRUE;
        want12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
        want12.descriptorBindingStorageBufferUpdateAfterBind = VK_TRUE;
        // M8 批③：蒙版光在 light.frag 按实例索引 uAtlases[]（draw 内不动态一致）
        want12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        want12.hostQueryReset = VK_TRUE;

        VkPhysicalDeviceDynamicRenderingFeatures wantDyn{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
        wantDyn.dynamicRendering = VK_TRUE;
        VkPhysicalDeviceSynchronization2Features wantSync2{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
        wantSync2.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan13Features want13{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        want13.dynamicRendering = VK_TRUE;
        want13.synchronization2 = VK_TRUE;

        VkDeviceCreateInfo devCI{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        devCI.queueCreateInfoCount = 1;
        devCI.pQueueCreateInfos = &queueCI;
        devCI.enabledExtensionCount = (uint32_t)deviceExts.size();
        devCI.ppEnabledExtensionNames = deviceExts.data();
        if (physProps.apiVersion >= VK_API_VERSION_1_3) {
            want13.pNext = &want12; // 13 → 12 特性链
            devCI.pNext = &want13;
        } else {
            wantDyn.pNext = &wantSync2; // 1.2 设备：KHR 扩展特性链挂 12 特性下
            want12.pNext = &wantDyn;
            devCI.pNext = &want12;
        }
        VK_CHECK(vkCreateDevice(physical, &devCI, nullptr, &device));
        vkGetDeviceQueue(device, graphicsFamily, 0, &queue);

        {
            VmaAllocatorCreateInfo ci{};
            ci.physicalDevice = physical;
            ci.device = device;
            ci.instance = instance;
            ci.vulkanApiVersion = std::min(physProps.apiVersion, (uint32_t)VK_API_VERSION_1_3);
            VK_CHECK(vmaCreateAllocator(&ci, &allocator));
        }

        info.deviceName = physProps.deviceName;
        info.apiVersion = physProps.apiVersion;
        info.discrete = physProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        info.timestampsSupported = physProps.limits.timestampComputeAndGraphics != 0;
    }

    void CreateCommandInfrastructure() {
        {
            VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            ci.queueFamilyIndex = graphicsFamily;
            VK_CHECK(vkCreateCommandPool(device, &ci, nullptr, &cmdPool));
            ci.flags = 0;
            VK_CHECK(vkCreateCommandPool(device, &ci, nullptr, &uploadPool));
        }
        for (auto& s : slots) {
            VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ci.commandPool = cmdPool;
            ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ci.commandBufferCount = 1;
            VK_CHECK(vkAllocateCommandBuffers(device, &ci, &s.cmd));
            VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            VK_CHECK(vkCreateFence(device, &fci, nullptr, &s.inFlight));
        }
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VK_CHECK(vkCreateFence(device, &fci, nullptr, &acquireFence));
    }

    void CreateBindless() {
        const VkDescriptorBindingFlags bindFlags =
            VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
        VkDescriptorSetLayoutBinding bindings[3]{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        bindings[0].descriptorCount = kMaxTextureSlots;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        bindings[1].descriptorCount = kMaxSamplerSlots;
        bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[2].descriptorCount = kRingSsboSlots;
        bindings[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        // 采样器数组：PARTIALLY_BOUND（未用槽不校验）但无需 UPDATE_AFTER_BIND（只在首帧前写）
        VkDescriptorBindingFlags flagArr[3] = {bindFlags, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT,
                                               bindFlags};
        VkDescriptorSetLayoutBindingFlagsCreateInfo bfci{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        bfci.bindingCount = 3;
        bfci.pBindingFlags = flagArr;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, &bfci};
        lci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        lci.bindingCount = 3;
        lci.pBindings = bindings;
        VK_CHECK(vkCreateDescriptorSetLayout(device, &lci, nullptr, &bindlessLayout));

        VkDescriptorPoolSize sizes[3]{{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxTextureSlots},
                                      {VK_DESCRIPTOR_TYPE_SAMPLER, kMaxSamplerSlots},
                                      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4}};
        VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pci.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        pci.maxSets = 1;
        pci.poolSizeCount = 3;
        pci.pPoolSizes = sizes;
        VK_CHECK(vkCreateDescriptorPool(device, &pci, nullptr, &bindlessPool));

        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = bindlessPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &bindlessLayout;
        VK_CHECK(vkAllocateDescriptorSets(device, &ai, &bindlessSet));
        for (auto& id : boundStorageBufferIds) id = 0;
        for (auto& id : boundTextureIds) id = 0;

        // 管线布局：set0 bindless + 128B push constant（vert|frag）
        VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               kMaxPushConstants};
        VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &bindlessLayout;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pc;
        VK_CHECK(vkCreatePipelineLayout(device, &plci, nullptr, &pipelineLayout));
    }

    void LoadPipelineCache() {
        VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        std::vector<char> initial;
        if (desc.pipelineCachePath) {
            std::error_code ec;
            std::filesystem::path p(desc.pipelineCachePath);
            // #42（M8.5 评审）：exists 只证路径在，不证可读（权限/独占锁/路径实为
            // 目录）；流打开失败时 tellg() 返回 -1，(size_t) 转换得 SIZE_MAX →
            // resize(SIZE_MAX) 抛 length_error → terminate（Engine 内禁异常纪律）。
            // 打开检查 + tellg ≤ 0 一并跳过（原 `!ec` 恒真是死条件，顺删）
            if (std::filesystem::exists(p, ec)) {
                std::ifstream f(p, std::ios::binary);
                if (f) {
                    f.seekg(0, std::ios::end);
                    const std::streampos end = f.tellg();
                    f.seekg(0, std::ios::beg);
                    const size_t size = end > 0 ? (size_t)end : 0;
                    if (size > 16) {
                        initial.resize(size);
                        f.read(initial.data(), (std::streamsize)size);
                        ci.initialDataSize = size;
                        ci.pInitialData = initial.data();
                        LEMON_LOG("pipeline cache loaded: %s (%zu bytes)",
                                  desc.pipelineCachePath, size);
                    }
                }
            }
        }
        VkResult r = vkCreatePipelineCache(device, &ci, nullptr, &pipelineCache);
        if (r != VK_SUCCESS && ci.initialDataSize > 0) {
            // 磁盘缓存损坏（截断/异机数据）在 Vulkan 语义里是可恢复的缓存未命中：
            // 弃档 + 空缓存重建，不让启动断言崩溃（BUG-1，2026-09-23 测试轮）
            LEMON_WARN("pipeline cache data rejected (%s) — discarding %s, rebuilding",
                       VkResultName(r), desc.pipelineCachePath);
            std::error_code ec;
            std::filesystem::remove(std::filesystem::path(desc.pipelineCachePath), ec);
            ci.initialDataSize = 0;
            ci.pInitialData = nullptr;
            r = vkCreatePipelineCache(device, &ci, nullptr, &pipelineCache);
        }
        if (r != VK_SUCCESS) {
            LEMON_ASSERT(false, "Vulkan error %s(%d) at %s:%d", VkResultName(r), (int)r,
                         __FILE__, __LINE__);
        }
    }

    // ---------------------------------------------------------------- 交换链
    void DestroySwapchainObjects() {
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
        for (auto s : presentSemaphores) vkDestroySemaphore(device, s, nullptr);
        presentSemaphores.clear();
        for (auto v : swapViews) vkDestroyImageView(device, v, nullptr);
        swapViews.clear();
        swapImages.clear();
    }

    bool CreateSwapchainObjects() {
        VkSurfaceCapabilitiesKHR caps;
        VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps));
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        VkExtent2D extent{};
        if (caps.currentExtent.width == UINT32_MAX) {
            extent.width =
                std::clamp((uint32_t)w, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height =
                std::clamp((uint32_t)h, caps.minImageExtent.height, caps.maxImageExtent.height);
        } else {
            extent = caps.currentExtent;
        }
        if (extent.width == 0 || extent.height == 0) return false;

        VkSurfaceFormatKHR format{};
        {
            uint32_t n = 0;
            VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, nullptr));
            std::vector<VkSurfaceFormatKHR> fmts(n);
            VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, fmts.data()));
            format = fmts[0];
            // Gamma 直通工作流（02 §8）：交换链必须选 UNORM 变体。引擎贴图全链是
            // sRGB 字节直通（TextureDesc 默认 UNORM + composite gamma 空间直乘），
            // _SRGB 附件会让硬件对每次写入附加 linear→sRGB 编码 → 双重 gamma，
            // 全画面灰白失原色（2026-10-14 用户实报，像素级归因 v^(1/2.2) 吻合）
            for (auto& f : fmts)
                if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                    f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { format = f; break; }
            if (format.format != VK_FORMAT_B8G8R8A8_UNORM &&
                format.format != VK_FORMAT_R8G8B8A8_UNORM) // 极端 surface 兜底：仅 _SRGB 可用时保运行
                for (auto& f : fmts)
                    if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
                        f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { format = f; break; }
        }
        {
            uint32_t n = 0;
            VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, nullptr));
            std::vector<VkPresentModeKHR> modes(n);
            VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, modes.data()));
            auto has = [&](VkPresentModeKHR m) {
                return std::find(modes.begin(), modes.end(), m) != modes.end();
            };
            // FIFO 保底；AutoBest→MAILBOX(无则 FIFO)；Immediate 仅 bench（02 §3.5）
            if (presentPref == PresentModePref::Immediate)
                presentMode =
                    has(VK_PRESENT_MODE_IMMEDIATE_KHR)
                        ? VK_PRESENT_MODE_IMMEDIATE_KHR
                        : (has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR
                                                             : VK_PRESENT_MODE_FIFO_KHR);
            else if (presentPref == PresentModePref::AutoBest)
                presentMode = has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR
                                                               : VK_PRESENT_MODE_FIFO_KHR;
            else
                presentMode = VK_PRESENT_MODE_FIFO_KHR;
        }

        uint32_t imageCount =
            std::clamp<uint32_t>(3, caps.minImageCount, caps.maxImageCount ? caps.maxImageCount : 8);
        // F-12（2026-09-24）：usage/alpha 按 surface 能力交集选择——硬请求
        // TRANSFER_SRC/OPAQUE 在部分 surface（Wayland/远程桌面/VM）会整链创建失败。
        // COLOR_ATTACHMENT 是渲染硬前提；TRANSFER_SRC 仅供调试截屏，缺能力时降级。
        VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)
            usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        else
            LEMON_WARN("swapchain: surface 不支持 TRANSFER_SRC——调试截屏在该 surface 降级不可用");
        // 合成 alpha：优先 OPAQUE（2D 不透明窗口），按 supportedCompositeAlpha 回退
        // （规范保证至少一位置位）
        VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR))
            alpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)
                        ? VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
                        : (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)
                              ? VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR
                              : VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface;
        ci.minImageCount = imageCount;
        ci.imageFormat = format.format;
        ci.imageColorSpace = format.colorSpace;
        ci.imageExtent = extent;
        ci.imageArrayLayers = 1;
        ci.imageUsage = usage;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = alpha;
        ci.presentMode = presentMode;
        ci.clipped = VK_TRUE;
        VK_CHECK(vkCreateSwapchainKHR(device, &ci, nullptr, &swapchain));

        uint32_t n = 0;
        VK_CHECK(vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr));
        swapImages.resize(n);
        VK_CHECK(vkGetSwapchainImagesKHR(device, swapchain, &n, swapImages.data()));
        swapFormat = format.format;
        swapExtent = extent;

        swapViews.resize(n);
        for (uint32_t i = 0; i < n; ++i) {
            VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vci.image = swapImages[i];
            vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vci.format = swapFormat;
            vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VK_CHECK(vkCreateImageView(device, &vci, nullptr, &swapViews[i]));
        }
        presentSemaphores.resize(n);
        for (uint32_t i = 0; i < n; ++i) {
            VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VK_CHECK(vkCreateSemaphore(device, &sci, nullptr, &presentSemaphores[i]));
        }
        LEMON_LOG("swapchain: %ux%u images=%u present=%s", extent.width, extent.height, n,
                  presentMode == VK_PRESENT_MODE_FIFO_KHR        ? "FIFO"
                  : presentMode == VK_PRESENT_MODE_MAILBOX_KHR   ? "MAILBOX"
                  : presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "IMMEDIATE"
                                                                 : "?");
        return true;
    }

    // ------------------------------------------------------------ 一次性提交
    // 返回 false = 设备丢失（本次未执行/结果不可信，调用方放弃后续上传即可）。
    // 对 DEVICE_LOST 特判不走 VK_CHECK abort（review 2026-10-09 M3）：设备丢失
    // 瞬间编辑器后台导入/缩略图懒加载若正在上传即整进程 abort，丢用户全部未保存
    // 工作——帧循环同类错误本就显式走 HandleDeviceLost 完整恢复，此处对齐
    bool ImmediateSubmit(const std::function<void(VkCommandBuffer)>& record) {
        // 只看 lossPending（= 丢失已探明、恢复未启动）：HandleDeviceLost 重建期
        // deviceLost 虽为真，但 recreateCallbacks 的重上传必须在新设备上照常执行
        if (lossPending) return false;
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = uploadPool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VK_CHECK(vkAllocateCommandBuffers(device, &ai, &cmd));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
        record(cmd);
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        const VkResult sr = vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        if (sr == VK_ERROR_DEVICE_LOST) {
            lossPending = true;
            LogMsg(LogLevel::Error,
                   "immediate submit: device lost — recovery deferred to next frame");
            vkFreeCommandBuffers(device, uploadPool, 1, &cmd); // 丢失设备上 no-op，规范安全
            return false;
        }
        VK_CHECK(sr);
        const VkResult wr = vkQueueWaitIdle(queue);
        if (wr == VK_ERROR_DEVICE_LOST) {
            lossPending = true;
            LogMsg(LogLevel::Error,
                   "immediate submit wait: device lost — recovery deferred to next frame");
            vkFreeCommandBuffers(device, uploadPool, 1, &cmd);
            return false;
        }
        VK_CHECK(wr);
        vkFreeCommandBuffers(device, uploadPool, 1, &cmd);
        return true;
    }

    void TransitionImage(VkCommandBuffer cmd, VkImage image, uint32_t levelCount,
                         VkImageLayout oldL, VkImageLayout newL, VkAccessFlags srcAccess,
                         VkPipelineStageFlags srcStage, VkAccessFlags dstAccess,
                         VkPipelineStageFlags dstStage, uint32_t baseLevel = 0) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, baseLevel, levelCount, 0, 1};
        b.oldLayout = oldL;
        b.newLayout = newL;
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    }

    // ---------------------------------------------------------------- 丢失
    void DestroyAllGpuState() {
        DestroySwapchainObjects();
        for (auto& r : buffers)
            if (r.buf) vmaDestroyBuffer(allocator, r.buf, r.alloc);
        buffers.clear(); bufferFree.clear();
        captureBuffer = {};
        texCaptureBuffer = {};
        texCaptureW = texCaptureH = 0;
        for (auto& r : textures) {
            if (r.view) vkDestroyImageView(device, r.view, nullptr);
            if (r.image) vmaDestroyImage(allocator, r.image, r.alloc);
        }
        textures.clear(); textureFree.clear();
        dummyTex = {}; // 含 dummy（随上面循环销毁；重建后惰性重造）
        for (auto& r : samplers)
            if (r.sampler) vkDestroySampler(device, r.sampler, nullptr);
        samplers.clear(); samplerFree.clear();
        for (auto& r : shaders)
            if (r.module) vkDestroyShaderModule(device, r.module, nullptr);
        shaders.clear(); shaderFree.clear(); shaderByHash.clear();
        for (auto& r : pipelines)
            if (r.pipe) vkDestroyPipeline(device, r.pipe, nullptr);
        pipelines.clear(); pipelineFree.clear();
        if (tsPool) vkDestroyQueryPool(device, tsPool, nullptr);
        tsPool = VK_NULL_HANDLE;
        timestamps = false;
        if (pipelineCache) vkDestroyPipelineCache(device, pipelineCache, nullptr);
        pipelineCache = VK_NULL_HANDLE;
        if (pipelineLayout) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        pipelineLayout = VK_NULL_HANDLE;
        bindlessSet = VK_NULL_HANDLE; // UPDATE_AFTER_BIND 池不支持 free 单 set，随池销毁
        for (auto& id : boundStorageBufferIds) id = 0;
        for (auto& id : boundTextureIds) id = 0;
        if (bindlessPool) vkDestroyDescriptorPool(device, bindlessPool, nullptr);
        bindlessPool = VK_NULL_HANDLE;
        if (bindlessLayout) vkDestroyDescriptorSetLayout(device, bindlessLayout, nullptr);
        bindlessLayout = VK_NULL_HANDLE;
        for (auto& s : slots) {
            s.cmd = VK_NULL_HANDLE;
            if (s.inFlight) vkDestroyFence(device, s.inFlight, nullptr);
            s.inFlight = VK_NULL_HANDLE;
        }
        if (acquireFence) vkDestroyFence(device, acquireFence, nullptr);
        acquireFence = VK_NULL_HANDLE;
        if (cmdPool) vkDestroyCommandPool(device, cmdPool, nullptr);
        cmdPool = VK_NULL_HANDLE;
        if (uploadPool) vkDestroyCommandPool(device, uploadPool, nullptr);
        uploadPool = VK_NULL_HANDLE;
    }

    void HandleDeviceLost(const char* reason) {
        if (deviceLost) return;
        deviceLost = true;
        LogMsg(LogLevel::Error, "device lost (%s) — rebuilding all GPU state", reason);
        vkDeviceWaitIdle(device); // 尽力而为；丢失态失败不致命

        // 原生对象持有者的合法释放窗口（review 2026-10-02 #24）：设备已丢失但
        // 句柄未销毁——ImGui_ImplVulkan_Shutdown 等直接释放调用在此规范允许
        // （丢失设备上可能 no-op）；一旦走完下面的销毁序列就是死句柄 UB
        for (auto& cb : preDestroyCallbacks) {
            LEMON_LOG("pre-destroy: %s", cb.name);
            cb.fn(*ownerDevice);
        }

        DestroyAllGpuState();
        vmaDestroyAllocator(allocator);
        allocator = VK_NULL_HANDLE;
        vkDestroyDevice(device, nullptr);
        device = VK_NULL_HANDLE;
        // 桥缓存随旧设备整体作废（review 2026-10-02 #1）：不重置则下次
        // GetInternalBridge 返回已销毁的旧 VkDevice/VmaAllocator，RmlUi 后端
        // 重建路径在其上创建资源 = UB
        bridgeFilled = false;

        PickPhysicalAndLogical();
        CreateCommandInfrastructure();
        CreateBindless();
        LoadPipelineCache();
        if (wantTimestamps) EnableTimestampsInternal();
        // 按注册顺序重建引擎侧资源（纹理重上传/几何与实例缓冲/管线经缓存重建）
        for (auto& cb : recreateCallbacks) {
            LEMON_LOG("recreate: %s", cb.name);
            cb.fn(*ownerDevice);
        }
        deviceLost = false;
        // lossPending 不在此清（b11b 复审 R1）：重建期再次探明的丢失（recreate
        // 回调上传撞 DEVICE_LOST 置位）须保留——下帧 AcquireNextImage 头部消费
        // 路径不触设备即再走一轮恢复；若在此清掉，下帧会先撞 VK_CHECK(
        // vkResetFences)，持续丢失设备上该调用可返回 DEVICE_LOST 直接 abort
    }

    bool wantTimestamps = false;
    Device* ownerDevice = nullptr;

    void EnableTimestampsInternal() {
        if (!info.timestampsSupported) return;
        VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        ci.queryType = VK_QUERY_TYPE_TIMESTAMP;
        ci.queryCount = kFramesInFlight * 2;
        VK_CHECK(vkCreateQueryPool(device, &ci, nullptr, &tsPool));
        vkResetQueryPool(device, tsPool, 0, kFramesInFlight * 2); // 创建后必须先重置才能使用
        timestamps = true;
    }

    template <typename Res>
    uint32_t AllocId(std::vector<Res>& table, std::vector<uint32_t>& freeList) {
        if (!freeList.empty()) {
            uint32_t id = freeList.back();
            freeList.pop_back();
            return id;
        }
        table.emplace_back();
        return (uint32_t)table.size(); // 句柄 = 下标+1
    }
};

// ------------------------------------------------------------- Device API --
Device::Device() = default;
Device::~Device() {
    if (!m) return;
    if (m->device) {
        vkDeviceWaitIdle(m->device);
        SavePipelineCache();
        m->DestroyAllGpuState();
        vmaDestroyAllocator(m->allocator);
        vkDestroyDevice(m->device, nullptr);
    }
    if (m->surface) vkDestroySurfaceKHR(m->instance, m->surface, nullptr);
    if (m->messenger) {
        auto destroy = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
            m->instance, "vkDestroyDebugUtilsMessengerEXT");
        if (destroy) destroy(m->instance, m->messenger, nullptr);
    }
    if (m->instance) vkDestroyInstance(m->instance, nullptr);
}

std::unique_ptr<Device> Device::Create(const DeviceDesc& desc) {
    auto dev = std::unique_ptr<Device>(new Device());
    dev->m = std::make_unique<Impl>();
    dev->m->desc = desc;
    dev->m->ownerDevice = dev.get();
    dev->m->CreateInstance();
    return dev;
}

bool Device::CreateSwapchain(const SwapchainDesc& desc) {
    LEMON_ASSERT(desc.nativeWindow, "nativeWindow required");
    LEMON_ASSERT(!m->surface, "M1: single swapchain");
    m->window = (SDL_Window*)desc.nativeWindow;
    m->presentPref = desc.present;
    if (!SDL_Vulkan_CreateSurface(m->window, m->instance, nullptr, &m->surface)) {
        LEMON_ASSERT(false, "SDL_Vulkan_CreateSurface failed");
        return false;
    }
    m->PickPhysicalAndLogical();
    m->CreateCommandInfrastructure();
    m->CreateBindless();
    m->LoadPipelineCache();
    if (m->wantTimestamps) m->EnableTimestampsInternal();
    LEMON_LOG("device: %s (api %u.%u.%u, %s)", m->info.deviceName,
              VK_VERSION_MAJOR(m->info.apiVersion), VK_VERSION_MINOR(m->info.apiVersion),
              VK_VERSION_PATCH(m->info.apiVersion), m->info.discrete ? "discrete" : "integrated");
    return m->CreateSwapchainObjects();
}

bool Device::RecreateSwapchain() {
    vkDeviceWaitIdle(m->device);
    m->DestroySwapchainObjects();
    // 哨兵（评审 D2，2026-09-30）：新链尚未 acquire，旧 imageIndex 指向已销毁链的
    // 图像/信号量下标；EndFrameAndPresent 的断言靠它把"未取图即 present"变成响亮失败
    m->imageIndex = UINT32_MAX;
    return m->CreateSwapchainObjects();
}

Format Device::SwapchainFormat() const {
    switch (m->swapFormat) {
        case VK_FORMAT_B8G8R8A8_UNORM: return Format::BGRA8Unorm;
        case VK_FORMAT_B8G8R8A8_SRGB: return Format::BGRA8UnormSrgb;
        case VK_FORMAT_R8G8B8A8_SRGB: return Format::RGBA8UnormSrgb;
        case VK_FORMAT_R8G8B8A8_UNORM: return Format::RGBA8Unorm;
        default: return Format::Undefined;
    }
}
uint32_t Device::SwapchainWidth() const { return m->swapExtent.width; }
uint32_t Device::SwapchainHeight() const { return m->swapExtent.height; }
const char* Device::PresentModeName() const {
    switch (m->presentMode) {
        case VK_PRESENT_MODE_FIFO_KHR: return "FIFO";
        case VK_PRESENT_MODE_MAILBOX_KHR: return "MAILBOX";
        case VK_PRESENT_MODE_IMMEDIATE_KHR: return "IMMEDIATE";
        default: return "OTHER";
    }
}

Buffer Device::CreateBuffer(const BufferDesc& desc) {
    LEMON_ASSERT(desc.size > 0, "buffer size must be > 0");
    uint32_t id = m->AllocId(m->buffers, m->bufferFree);
    auto& r = m->buffers[id - 1];
    VkBufferUsageFlags usage = 0;
    if (desc.usage & (uint32_t)BufferUsage::Vertex) usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (desc.usage & (uint32_t)BufferUsage::Index) usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    if (desc.usage & (uint32_t)BufferUsage::Storage) usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (desc.usage & (uint32_t)BufferUsage::TransferSrc) usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (desc.usage & (uint32_t)BufferUsage::TransferDst) usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = desc.size;
    ci.usage = usage;
    if (desc.hostMapped) {
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                    VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        VK_CHECK(vmaCreateBuffer(m->allocator, &ci, &aci, &r.buf, &r.alloc, &info));
        r.mapped = info.pMappedData;
    } else {
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateBuffer(m->allocator, &ci, &aci, &r.buf, &r.alloc, nullptr));
        r.mapped = nullptr;
    }
    r.desc = desc;
    return Buffer{id};
}

void* Device::MapBuffer(Buffer b) { return m->buffers[b.id - 1].mapped; }

void Device::DestroyBuffer(Buffer b) {
    if (!b.IsValid()) return;
    auto& r = m->buffers[b.id - 1];
    LEMON_ASSERT(r.buf, "double destroy");
    vmaDestroyBuffer(m->allocator, r.buf, r.alloc);
    r = {};
    m->bufferFree.push_back(b.id);
    // 关键:句柄 id 会被空闲表复用——若不重置,扩容重建后 BindStorageBuffer
    // 会因"id 相同"跳过描述符重写,描述符悬空指向已销毁缓冲(实测画面错乱)
    for (auto& id : m->boundStorageBufferIds)
        if (id == b.id) id = 0;
}

Texture Device::CreateTexture(const TextureDesc& desc) {
    LEMON_ASSERT(desc.mipLevels == 1 || desc.generateMips, "multi-mip requires generateMips");
    uint32_t id = m->AllocId(m->textures, m->textureFree);
    auto& r = m->textures[id - 1];
    r.realMipLevels =
        desc.generateMips
            ? (uint32_t)std::floor(std::log2((double)std::max(desc.width, desc.height))) + 1
            : 1;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = ToVk(desc.format);
    ci.extent = {desc.width, desc.height, 1};
    ci.mipLevels = r.realMipLevels;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // SRC 供 mip blit
    if (desc.renderTarget) ci.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; // 视口离屏 RT（#11）
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    VK_CHECK(vmaCreateImage(m->allocator, &ci, &aci, &r.image, &r.alloc, nullptr));

    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = r.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = ToVk(desc.format);
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, r.realMipLevels, 0, 1};
    VK_CHECK(vkCreateImageView(m->device, &vci, nullptr, &r.view));
    r.desc = desc;
    return Texture{id};
}

bool Device::UploadTexture(Texture t, const void* rgba8Pixels, uint64_t byteSize) {
    // 批⑪ #M4：单张 = 批量1（共核同码）
    TextureUpload up{t, rgba8Pixels, byteSize};
    return UploadTextures(&up, 1);
}

bool Device::UploadTextures(const TextureUpload* uploads, uint32_t count) {
    if (count == 0) return true;
    if (m->lossPending) return false; // M3：已探明丢失（恢复未启动）——重建回调期放行
    // 批⑪ #M4：逐张建 staging（CPU 侧堆分配 + memcpy），全部录制进单个命令缓冲
    // 一次 submit + 一次 waitIdle——原每张一次全设备同步（管线排空 × N）。
    // 单张录制体（原 UploadTexture lambda 体逐行未动；Device::Impl 私有 → 内联 lambda）
    auto recordOne = [this](VkCommandBuffer cmd, const TextureRes& r, VkBuffer staging) {
        const VkImage img = r.image;
    const uint32_t levels = r.realMipLevels;
    m->TransitionImage(cmd, img, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {r.desc.width, r.desc.height, 1};
    vkCmdCopyBufferToImage(cmd, staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    if (levels > 1) {
        m->TransitionImage(cmd, img, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT);
        for (uint32_t i = 1; i < levels; ++i) {
            // mip 链逐层 blit：屏障必须打到本次的目标层 i（旧代码缺 baseLevel，
            // 全打在 level 0 上，blit 源/目的布局双双不符，验证层必报错）
            m->TransitionImage(cmd, img, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, i);
            int32_t srcW = std::max(1, (int32_t)r.desc.width >> (i - 1));
            int32_t srcH = std::max(1, (int32_t)r.desc.height >> (i - 1));
            int32_t dstW = std::max(1, (int32_t)r.desc.width >> i);
            int32_t dstH = std::max(1, (int32_t)r.desc.height >> i);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1};
            blit.srcOffsets[1] = {srcW, srcH, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
            blit.dstOffsets[1] = {dstW, dstH, 1};
            vkCmdBlitImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, img,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            m->TransitionImage(cmd, img, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, i);
        }
        m->TransitionImage(cmd, img, levels, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    } else {
        m->TransitionImage(cmd, img, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
    };
    struct Staging {
        VkBuffer buffer;
        VmaAllocation alloc;
        const TextureRes* rec;
    };
    std::vector<Staging> stagings;
    stagings.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        auto& r = m->textures[uploads[i].tex.id - 1];
        LEMON_ASSERT(r.image, "invalid texture");
        LEMON_ASSERT(uploads[i].byteSize >=
                         (uint64_t)r.desc.width * r.desc.height * 4,
                     "pixel data too small");
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size = uploads[i].byteSize;
        ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                    VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        VkBuffer staging = VK_NULL_HANDLE;
        VmaAllocation stagingAlloc = VK_NULL_HANDLE;
        VK_CHECK(vmaCreateBuffer(m->allocator, &ci, &aci, &staging, &stagingAlloc, &info));
        std::memcpy(info.pMappedData, uploads[i].rgba8Pixels, (size_t)uploads[i].byteSize);
        // L2（review 2026-10-09）：staging 写后显式 flush——HOST_COHERENT 非 required
        //（AUTO_PREFER_HOST 可选非一致类型），不 flush 则 GPU 读陈旧；coherent 上零成本
        vmaFlushAllocation(m->allocator, stagingAlloc, 0, VK_WHOLE_SIZE);
        stagings.push_back({staging, stagingAlloc, &r});
    }
    const bool ok = m->ImmediateSubmit([&](VkCommandBuffer cmd) {
        for (uint32_t i = 0; i < count; ++i)
            recordOne(cmd, *stagings[i].rec, stagings[i].buffer);
    });
    for (const Staging& s : stagings) vmaDestroyBuffer(m->allocator, s.buffer, s.alloc);
    return ok;
}

void Device::DestroyTexture(Texture t) {
    if (!t.IsValid()) return;
    // lossPending 早退（M8.5 review 高①）：帧外提交探明的丢失（恢复未启动）期间
    // 旧 device/allocator 已不可用，槽位兜底会走 DummyView()→CreateTexture 在已
    // 丢失设备上建图即 VK_CHECK abort——M3 修掉的「丢失瞬间后台路径整进程 abort」
    // 同族窗口。整个纹理集随设备重建销毁，无需也不应做槽位改写/逐句柄释放，
    // 调用方放弃后续即可（与 ImmediateSubmit/UploadTextures 的早退口径对齐）。
    if (m->lossPending) return;
    // #7：先做 bindless 槽兜底——仍在指向本纹理的槽（调用方未重绑的窗口期）改写
    // 为 dummy 黑 view，防后续帧采样已销毁 view。注意先于 `auto& r` 取引用：
    // DummyView() 走 CreateTexture 可能扩容 textures 向量使旧引用失效。设备丢失
    // 撤卸期跳过（整个集随池销毁，重建后由持有者重绑）。
    if (!m->deviceLost) {
        for (uint32_t slot = 0; slot < kMaxTextureSlots; ++slot) {
            if (m->boundTextureIds[slot] != t.id) continue;
            m->boundTextureIds[slot] = 0;
            if (VkImageView v = m->DummyView()) {
                VkDescriptorImageInfo info{};
                info.imageView = v;
                info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                write.dstSet = m->bindlessSet;
                write.dstBinding = 0;
                write.dstArrayElement = slot;
                write.descriptorCount = 1;
                write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                write.pImageInfo = &info;
                vkUpdateDescriptorSets(m->device, 1, &write, 0, nullptr);
            }
            LEMON_LOG("DestroyTexture: slot %u 曾指向被销毁纹理 id=%u — 已改写 dummy"
                      "（合法重建流：热重导入/换项目即期重绑同场景）",
                      slot, t.id);
        }
    }
    auto& r = m->textures[t.id - 1];
    LEMON_ASSERT(r.image, "double destroy");
    vkDestroyImageView(m->device, r.view, nullptr);
    vmaDestroyImage(m->allocator, r.image, r.alloc);
    r = {};
    m->textureFree.push_back(t.id);
}

Sampler Device::CreateSampler(const SamplerDesc& desc) {
    uint32_t id = m->AllocId(m->samplers, m->samplerFree);
    auto& r = m->samplers[id - 1];
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = desc.mag == FilterMode::Point ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    ci.minFilter = desc.min == FilterMode::Point ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = desc.u == AddressMode::Repeat       ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                      : desc.u == AddressMode::MirrorRepeat
                          ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT
                          : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.addressModeV = desc.v == AddressMode::Repeat       ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                      : desc.v == AddressMode::MirrorRepeat
                          ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT
                          : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.maxLod = 16.0f;
    VK_CHECK(vkCreateSampler(m->device, &ci, nullptr, &r.sampler));
    return Sampler{id};
}

Shader Device::CreateShader(ShaderStage stage, const uint32_t* spirv, size_t wordCount) {
    (void)stage;
    uint64_t hash = HashWords(spirv, wordCount);
    auto it = m->shaderByHash.find(hash);
    if (it != m->shaderByHash.end()) return Shader{it->second}; // 同 SPIR-V 复用模块

    uint32_t id = m->AllocId(m->shaders, m->shaderFree);
    auto& r = m->shaders[id - 1];
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = wordCount * sizeof(uint32_t);
    ci.pCode = spirv;
    VK_CHECK(vkCreateShaderModule(m->device, &ci, nullptr, &r.module));
    r.hash = hash;
    m->shaderByHash[hash] = id;
    return Shader{id};
}

Pipeline Device::CreatePipeline(const PipelineDesc& desc) {
    LEMON_ASSERT(desc.vs.IsValid() && desc.fs.IsValid(), "pipeline needs both stages");
    uint32_t id = m->AllocId(m->pipelines, m->pipelineFree);
    auto& r = m->pipelines[id - 1];

    auto& vsMod = m->shaders[desc.vs.id - 1];
    auto& fsMod = m->shaders[desc.fs.id - 1];
    VkPipelineShaderStageCreateInfo stages[2]{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_VERTEX_BIT, vsMod.module, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_FRAGMENT_BIT, fsMod.module, "main", nullptr}};

    // 路径 A 固定顶点输入：binding0 = 单位四边形角点 vec2（实例数据走 SSBO）
    VkVertexInputBindingDescription binding{0, sizeof(float) * 2, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attr{0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 1;
    vi.pVertexAttributeDescriptions = &attr;

    VkPipelineInputAssemblyStateCreateInfo ia{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vsState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vsState.viewportCount = 1;
    vsState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = desc.blend == BlendMode::Opaque ? VK_FALSE : VK_TRUE;
    blend.srcColorBlendFactor = BlendSrcColor(desc.blend);
    blend.dstColorBlendFactor = BlendDstColor(desc.blend);
    blend.colorBlendOp = BlendColorOp(desc.blend);
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    // Screen/Subtract（光贴图）：alpha 通道加法累积即可——composite 只消费 rgb
    blend.dstAlphaBlendFactor =
        (desc.blend == BlendMode::Opaque || desc.blend == BlendMode::Screen ||
         desc.blend == BlendMode::Subtract)
            ? VK_BLEND_FACTOR_ZERO
            : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;

    VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;

    VkFormat colorFmt = ToVk(desc.colorFormat);
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &colorFmt;

    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.stageCount = 2;
    ci.pStages = stages;
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vsState;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pColorBlendState = &cb;
    ci.pDynamicState = &dyn;
    ci.layout = m->pipelineLayout;
    ci.pNext = &rendering; // 动态渲染：无 renderPass/framebuffer 对象
    VK_CHECK(vkCreateGraphicsPipelines(m->device, m->pipelineCache, 1, &ci, nullptr, &r.pipe));
    m->pipelineCacheDirty = true;
    r.desc = desc;
    return Pipeline{id};
}

void Device::BindTextureToSlot(Texture t, uint32_t slot) {
    LEMON_ASSERT(t.IsValid() && slot < kMaxTextureSlots, "bad texture slot bind");
    auto& r = m->textures[t.id - 1];
    VkDescriptorImageInfo info{};
    info.imageView = r.view;
    info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = m->bindlessSet;
    write.dstBinding = 0;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    write.pImageInfo = &info;
    vkUpdateDescriptorSets(m->device, 1, &write, 0, nullptr);
    m->boundTextureIds[slot] = t.id; // #7 槽位记账（DestroyTexture 兜底用）
}

void Device::BindSamplerToSlot(Sampler s, uint32_t slot) {
    LEMON_ASSERT(s.IsValid() && slot < kMaxSamplerSlots, "bad sampler slot bind");
    auto& r = m->samplers[s.id - 1];
    VkDescriptorImageInfo info{};
    info.sampler = r.sampler;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = m->bindlessSet;
    write.dstBinding = 1;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    write.pImageInfo = &info;
    vkUpdateDescriptorSets(m->device, 1, &write, 0, nullptr);
}

AcquireResult Device::AcquireNextImage() {
    AcquireResult out;
    if (m->lossPending) { // M3（review 2026-10-09）：帧外提交探明的丢失在此恢复
        m->lossPending = false;
        m->HandleDeviceLost("immediate-submit");
        out.deviceLost = true;
        out.needsRecreate = true;
        return out;
    }
    if (!m->swapchain) { // 丢失重建后延后建链
        if (!m->CreateSwapchainObjects()) { out.needsRecreate = true; return out; }
    }
    VK_CHECK(vkResetFences(m->device, 1, &m->acquireFence));
    VkResult r = vkAcquireNextImageKHR(m->device, m->swapchain, UINT64_MAX, VK_NULL_HANDLE,
                                       m->acquireFence, &m->imageIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { out.needsRecreate = true; return out; }
    if (r == VK_ERROR_DEVICE_LOST) {
        m->HandleDeviceLost("acquire");
        out.deviceLost = true;
        out.needsRecreate = true;
        return out;
    }
    VK_CHECK(r == VK_SUBOPTIMAL_KHR ? VK_SUCCESS : r);
    VK_CHECK(vkWaitForFences(m->device, 1, &m->acquireFence, VK_TRUE, UINT64_MAX));
    out.imageIndex = (int32_t)m->imageIndex;
    return out;
}

CommandList& Device::BeginFrame() {
    uint32_t fi = (uint32_t)(m->frameCounter % kFramesInFlight);
    auto& slot = m->slots[fi];

    VK_CHECK(vkWaitForFences(m->device, 1, &slot.inFlight, VK_TRUE, UINT64_MAX));
    vkResetFences(m->device, 1, &slot.inFlight);

    // 时间戳：读上一轮本槽位结果并重置（fence 已保证该轮完成）
    if (m->timestamps && m->frameCounter >= kFramesInFlight) {
        uint32_t base = fi * 2;
        uint64_t ts[2] = {0, 0};
        VkResult qr = vkGetQueryPoolResults(m->device, m->tsPool, base, 2, sizeof(ts), ts,
                                            sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        if (qr == VK_SUCCESS && ts[1] >= ts[0]) {
            double period = (double)m->physProps.limits.timestampPeriod; // ns/tick
            m->lastTiming.gpuMs = (double)(ts[1] - ts[0]) * period / 1e6;
            m->lastTiming.valid = true;
        }
        vkResetQueryPool(m->device, m->tsPool, base, 2);
    }

    VK_CHECK(vkResetCommandBuffer(slot.cmd, 0));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(slot.cmd, &bi));

    m->cmdListImpl.cmd = slot.cmd;
    m->cmdListImpl.dev = (void*)m.get();
    m->cmdListImpl.frameSlot = fi;
    m->cmdListImpl.imageIndex = m->imageIndex;
    m->cmdList.m = &m->cmdListImpl;
    return m->cmdList;
}

void Device::EndFrameAndPresent(bool& needsRecreateOut, bool& deviceLostOut) {
    needsRecreateOut = false;
    deviceLostOut = false;
    // 重建后未重新 acquire 就 present = 用未获所有权的图像 + 越界 semaphore（评审 D2）
    LEMON_ASSERT(m->imageIndex != UINT32_MAX && m->imageIndex < m->presentSemaphores.size(),
                 "present without acquire (stale imageIndex after swapchain recreate)");
    uint32_t fi = (uint32_t)(m->frameCounter % kFramesInFlight);
    auto& slot = m->slots[fi];
    VK_CHECK(vkEndCommandBuffer(slot.cmd));

    // L2（review 2026-10-09）：hostMapped 常驻映射写路径统一 flush——AUTO_PREFER_HOST
    // + SEQUENTIAL_WRITE 下 HOST_COHERENT 非 required 非 preferred（dGPU 可选非一致
    // 类型），写后不 flush = GPU 读陈旧数据；coherent 上 VMA 内部直通零成本。
    //（RmlUiBackend.cpp:379 staging flush 同因先例——spike-04 dGPU 黑屏根因）
    for (const auto& r : m->buffers)
        if (r.mapped) vmaFlushAllocation(m->allocator, r.alloc, 0, VK_WHOLE_SIZE);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &slot.cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &m->presentSemaphores[m->imageIndex];
    VkResult submitted = vkQueueSubmit(m->queue, 1, &si, slot.inFlight);
    if (submitted == VK_ERROR_DEVICE_LOST) {
        m->HandleDeviceLost("submit");
        deviceLostOut = true;
        needsRecreateOut = true;
        ++m->frameCounter;
        return;
    }
    VK_CHECK(submitted);

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m->presentSemaphores[m->imageIndex];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m->swapchain;
    pi.pImageIndices = &m->imageIndex;
    VkResult presented = vkQueuePresentKHR(m->queue, &pi);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
        needsRecreateOut = true;
    } else if (presented == VK_ERROR_DEVICE_LOST) {
        m->HandleDeviceLost("present");
        deviceLostOut = true;
        needsRecreateOut = true;
    } else {
        VK_CHECK(presented);
    }
    ++m->frameCounter;
}

void Device::WaitIdle() { vkDeviceWaitIdle(m->device); }

void Device::EnableTimestamps() {
    if (m->timestamps) return;
    m->wantTimestamps = true;
    m->EnableTimestampsInternal();
}
FrameTiming Device::LastFrameTiming() const { return m->lastTiming; }

bool Device::IsDeviceLost() const { return m->deviceLost || m->lossPending; }

void Device::SimulateDeviceLoss() { m->HandleDeviceLost("simulated (acceptance hook)"); }

Device::RecreateCallbackId Device::AddRecreateCallback(const char* name,
                                                       std::function<void(Device&)> fn) {
    uint64_t id = m->nextRecreateCallbackId++;
    m->recreateCallbacks.push_back({id, name, std::move(fn)});
    return id;
}

void Device::RemoveRecreateCallback(RecreateCallbackId id) {
    auto& cbs = m->recreateCallbacks;
    for (size_t i = 0; i < cbs.size(); ++i)
        if (cbs[i].id == id) {
            cbs.erase(cbs.begin() + i);
            return;
        }
}

Device::RecreateCallbackId Device::AddPreDestroyCallback(const char* name,
                                                         std::function<void(Device&)> fn) {
    uint64_t id = m->nextRecreateCallbackId++; // 与 recreateCallbacks 共用发号器，token 全局唯一
    m->preDestroyCallbacks.push_back({id, name, std::move(fn)});
    return id;
}

void Device::RemovePreDestroyCallback(RecreateCallbackId id) {
    auto& cbs = m->preDestroyCallbacks;
    for (size_t i = 0; i < cbs.size(); ++i)
        if (cbs[i].id == id) {
            cbs.erase(cbs.begin() + i);
            return;
        }
}

void Device::SavePipelineCache() {
    if (!m->desc.pipelineCachePath || !m->pipelineCache || !m->pipelineCacheDirty) return;
    size_t size = 0;
    VK_CHECK(vkGetPipelineCacheData(m->device, m->pipelineCache, &size, nullptr));
    if (size == 0) return;
    std::vector<char> data(size);
    VK_CHECK(vkGetPipelineCacheData(m->device, m->pipelineCache, &size, data.data()));
    std::error_code ec;
    std::filesystem::path p(m->desc.pipelineCachePath);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    // 临时文件 + rename 原子替换：写入中途被杀/断电不留半截档（BUG-1 诱因），
    // rename 前完整落盘并关闭，目标路径任一时刻都是完整缓存或旧档。tmp 掺 pid
    // （#43 M8.5 评审）：固定 .tmp 无并发防护——双开编辑器共用 projectRoot 交叉
    // 写同一 tmp 再各自 rename = 半档可能被提升（FileOps L30 同口径）
    std::filesystem::path tmp = p;
    tmp += ".tmp." + std::to_string(CurrentProcessId());
    bool written = false;
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(data.data(), (std::streamsize)size);
        f.flush();
        written = f.good();
    }
    if (!written) {
        LEMON_WARN("pipeline cache write failed (%s bytes=%zu)", m->desc.pipelineCachePath, size);
        std::filesystem::remove(tmp, ec);
        return;
    }
    if (!RenameReplace(tmp.string(), p.string())) { // 覆盖语义见 FileOps（07 §3.6⑤）
        LEMON_WARN("pipeline cache rename failed: %s", m->desc.pipelineCachePath);
        std::filesystem::remove(tmp, ec);
        return;
    }
    m->pipelineCacheDirty = false;
    LEMON_LOG("pipeline cache saved: %s (%zu bytes)", m->desc.pipelineCachePath, size);
}

const DeviceInfo& Device::Info() const { return m->info; }

// F32：VkFormat 单源映射的豁免口出口（RmlUiBackend 与编辑器后端 glue 消费；
// 值形式零 Vulkan 头依赖——ToVk 定义见文件头部，唯一权威）
uint32_t VulkanFormatValue(Format f) { return (uint32_t)ToVk(f); }

VulkanInteropHandles Device::GetVulkanInterop() const {
    VulkanInteropHandles out;
    out.instance = (void*)m->instance;
    out.physicalDevice = (void*)m->physical;
    out.device = (void*)m->device;
    out.queue = (void*)m->queue;
    out.queueFamily = m->graphicsFamily;
    out.apiVersion = std::min(m->physProps.apiVersion, (uint32_t)VK_API_VERSION_1_3);
    out.swapchainImageCount = (uint32_t)m->swapImages.size();
    return out;
}

void* Device::GetVulkanTextureViewInterop(Texture t) {
    LEMON_ASSERT(t.IsValid(), "invalid texture for view interop");
    return (void*)m->textures[t.id - 1].view;
}

// ---- 内部桥（批③a ADR-014）：Renderer 兄弟后端（RmlUiBackend）专用 ----
const Device::InternalBridge& Device::GetInternalBridge() {
    if (!m->bridgeFilled) {
        m->bridgeCache.device = (void*)m->device;
        m->bridgeCache.physicalDevice = (void*)m->physical;
        m->bridgeCache.allocator = (void*)m->allocator;
        m->bridgeCache.queue = (void*)m->queue;
        m->bridgeCache.queueFamily = m->graphicsFamily;
        m->bridgeFilled = true;
    }
    return m->bridgeCache;
}

void Device::InternalImmediateSubmit(ImmediateRecordFn record, void* userData) {
    m->ImmediateSubmit([record, userData](VkCommandBuffer cmd) { record((void*)cmd, userData); });
}

// ------------------------------------------------------------- 调试截屏 --
void* CommandList::NativeCommandBuffer() const { return (void*)m->cmd; }

void CommandList::DebugRecordCapture() {
    auto* d = (Device::Impl*)m->dev;
    LEMON_ASSERT(m->cmd, "DebugRecordCapture must be called between BeginFrame and EndFrameAndPresent");

    const uint32_t w = d->swapExtent.width, h = d->swapExtent.height;
    const uint64_t size = (uint64_t)w * h * 4;
    if (!d->captureBuffer.IsValid() ||
        d->buffers[d->captureBuffer.id - 1].desc.size < size) {
        if (d->captureBuffer.IsValid()) d->ownerDevice->DestroyBuffer(d->captureBuffer);
        d->captureBuffer = d->ownerDevice->CreateBuffer({.size = size,
                                                        .usage = (uint32_t)BufferUsage::TransferDst,
                                                        .hostMapped = true,
                                                        .debugName = "debug-capture"});
    }

    VkImage image = d->swapImages[m->imageIndex];
    // EndPass 后图像在 PRESENT_SRC；借道 TRANSFER_SRC 拷出后归位
    d->TransitionImage(m->cmd, image, 1, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(m->cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           d->buffers[d->captureBuffer.id - 1].buf, 1, &copy);
    d->TransitionImage(m->cmd, image, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
}

void CommandList::DebugRecordTextureCapture(Texture tex) {
    // M4.7-P0：指定纹理回读（冒烟像素断言扫场景 RT——线性空间、无 UI 合成干扰，
    // 与 swapchain 截屏的 sRGB 空间解耦）。前置：该纹理已过 EndPass（SHADER_READ_ONLY）。
    auto* d = (Device::Impl*)m->dev;
    LEMON_ASSERT(m->cmd, "DebugRecordTextureCapture must be called between BeginFrame and EndFrameAndPresent");
    LEMON_ASSERT(tex.IsValid(), "DebugRecordTextureCapture: invalid texture");
    auto& r = d->textures[tex.id - 1];
    const uint32_t w = r.desc.width, h = r.desc.height;
    const uint64_t size = (uint64_t)w * h * 4;
    if (!d->texCaptureBuffer.IsValid() ||
        d->buffers[d->texCaptureBuffer.id - 1].desc.size < size) {
        if (d->texCaptureBuffer.IsValid()) d->ownerDevice->DestroyBuffer(d->texCaptureBuffer);
        d->texCaptureBuffer = d->ownerDevice->CreateBuffer({.size = size,
                                                            .usage = (uint32_t)BufferUsage::TransferDst,
                                                            .hostMapped = true,
                                                            .debugName = "debug-tex-capture"});
    }
    d->TransitionImage(m->cmd, r.image, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(m->cmd, r.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           d->buffers[d->texCaptureBuffer.id - 1].buf, 1, &copy);
    d->TransitionImage(m->cmd, r.image, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    d->texCaptureW = w;
    d->texCaptureH = h;
}

bool Device::DebugFetchTextureCapture(std::vector<uint8_t>& rgbaOut, uint32_t& w, uint32_t& h) {
    if (!m->texCaptureBuffer.IsValid()) return false;
    WaitIdle(); // 截屏非热路径：粗暴等待保证拷贝已完成
    w = m->texCaptureW;
    h = m->texCaptureH;
    if (w == 0 || h == 0) return false;
    const uint64_t size = (uint64_t)w * h * 4;
    rgbaOut.resize((size_t)size);
    // #12（M8.5 评审）：host 读前显式 invalidate——HOST_COHERENT 非 required
    // （上传路径 vmaFlushAllocation 同前提，L2），非一致堆（Windows dGPU BAR）
    // 上不 invalidate 会读到陈旧像素；一致内存上 VMA 内部直通零成本
    vmaInvalidateAllocation(m->allocator, m->buffers[m->texCaptureBuffer.id - 1].alloc, 0,
                            VK_WHOLE_SIZE);
    const uint8_t* src = (const uint8_t*)m->buffers[m->texCaptureBuffer.id - 1].mapped;
    std::memcpy(rgbaOut.data(), src, (size_t)size); // RT 一律 RGBA8；alpha 无意义
    return true;
}

bool Device::DebugFetchCapture(std::vector<uint8_t>& rgbaOut, uint32_t& w, uint32_t& h) {
    if (!m->captureBuffer.IsValid()) return false;
    WaitIdle(); // 截屏非热路径：粗暴等待保证拷贝已完成
    w = m->swapExtent.width;
    h = m->swapExtent.height;
    const uint64_t size = (uint64_t)w * h * 4;
    rgbaOut.resize((size_t)size);
    // #12：同 DebugFetchTextureCapture——非一致堆回读前 invalidate（写路径对称）
    vmaInvalidateAllocation(m->allocator, m->buffers[m->captureBuffer.id - 1].alloc, 0,
                            VK_WHOLE_SIZE);
    const uint8_t* src = (const uint8_t*)m->buffers[m->captureBuffer.id - 1].mapped;
    const bool bgra = m->swapFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                      m->swapFormat == VK_FORMAT_B8G8R8A8_UNORM;
    for (uint64_t i = 0; i < size; i += 4) {
        rgbaOut[i + 0] = bgra ? src[i + 2] : src[i + 0];
        rgbaOut[i + 1] = src[i + 1];
        rgbaOut[i + 2] = bgra ? src[i + 0] : src[i + 2];
        rgbaOut[i + 3] = 255; // 不透明合成，alpha 无意义
    }
    return true;
}

// ----------------------------------------------------------- CommandList --
namespace {
/// 通用动态渲染块开启（swapchain / 离屏共用；old=UNDEFINED 是获取屏障规范写法）。
/// srcStage/srcAccess 默认 TOP_OF_PIPE/0（首作用域空集——交换链图像由 acquire
/// 语义背书）；持久离屏 RT 传 FRAGMENT_SHADER+SHADER_READ（review 2026-10-09
/// M1）：帧 N-1 尾部 UI 采样读同一 image 可能仍在途（submit 间无 GPU 端依赖），
/// 空首作用域 = WAR 竞态偶发残影/撕裂；pipeline barrier 的执行依赖跨 submit
/// 边界有效，可对先前提交的采样建立依赖
void BeginDynamicRendering(VkCommandBuffer cmd, VkImageView view, uint32_t w, uint32_t h,
                           const float clearColor[4], VkImage image,
                           VkPipelineStageFlags dstStage,
                           VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VkAccessFlags srcAccess = 0) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{clearColor[0], clearColor[1], clearColor[2], clearColor[3]}};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {w, h}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &ri);
}
} // namespace

void CommandList::BeginPass(Format colorFormat, uint32_t w, uint32_t h, const float clearColor[4]) {
    (void)colorFormat;
    auto* d = (Device::Impl*)m->dev;
    m->offscreenTarget = {}; // 输出 RT 显式声明（#11）：本块目标 = 交换链
    if (d->timestamps)
        vkCmdWriteTimestamp(m->cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, d->tsPool, m->frameSlot * 2);
    BeginDynamicRendering(m->cmd, d->swapViews[m->imageIndex], w, h, clearColor,
                          d->swapImages[m->imageIndex], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
}

void CommandList::BeginOffscreenPass(Texture target, const float clearColor[4]) {
    auto* d = (Device::Impl*)m->dev;
    LEMON_ASSERT(target.IsValid(), "BeginOffscreenPass: invalid target");
    auto& r = d->textures[target.id - 1];
    LEMON_ASSERT(r.desc.renderTarget, "BeginOffscreenPass: texture not created as renderTarget");
    m->offscreenTarget = target;
    // 时间戳只记交换链 pass（查询池 = 2 槽/帧按单 pass 设计；离屏多 pass 会超写，
    // M4.2 口径：GPU ms = UI pass，视口 GPU 成本经 --stats 单独量）
    // M1 获取屏障接线（review 2026-10-09 拍板、M8 批④ 评审轮补线）：持久离屏 RT
    // 传 FRAGMENT_SHADER+SHADER_READ 首作用域——帧 N-1 的采样读（ImGui 采样 gameRT/
    // FX 链采样 fxScene/bloom）可能仍在途，空首作用域 = WAR 竞态；跨 submit 的执行
    // 依赖对先前提交的采样建立序（本批离屏 ping-pong + 跨帧 FX 采样为首个重消费面）
    BeginDynamicRendering(m->cmd, r.view, r.desc.width, r.desc.height, clearColor, r.image,
                          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                          VK_ACCESS_SHADER_READ_BIT);
}

void CommandList::EndPass() {
    vkCmdEndRendering(m->cmd);
    auto* d = (Device::Impl*)m->dev;
    // 时间戳配对：仅交换链块（与 BeginPass 的写入约定一致；离屏块见其注释）
    if (d->timestamps && !m->offscreenTarget.IsValid())
        vkCmdWriteTimestamp(m->cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, d->tsPool,
                            m->frameSlot * 2 + 1);

    if (m->offscreenTarget.IsValid()) {
        // 离屏块：COLOR_ATTACHMENT → SHADER_READ_ONLY（UI 采样；下帧 Begin 再 UNDEFINED 重取）
        auto& r = d->textures[m->offscreenTarget.id - 1];
        d->TransitionImage(m->cmd, r.image, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                           VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        m->offscreenTarget = {};
        return;
    }

    // 交换链：COLOR_ATTACHMENT → PRESENT_SRC
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = d->swapImages[m->imageIndex];
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstAccessMask = 0;
    vkCmdPipelineBarrier(m->cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void CommandList::BindPipeline(Pipeline p) {
    auto* d = (Device::Impl*)m->dev;
    vkCmdBindPipeline(m->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipelines[p.id - 1].pipe);
}

void CommandList::BindQuadGeometry(Buffer cornerVB, Buffer indexIB) {
    auto* d = (Device::Impl*)m->dev;
    VkBuffer vb = d->buffers[cornerVB.id - 1].buf;
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(m->cmd, 0, 1, &vb, &offset);
    vkCmdBindIndexBuffer(m->cmd, d->buffers[indexIB.id - 1].buf, 0, VK_INDEX_TYPE_UINT16);
}

void CommandList::BindGlobalDescriptors() {
    auto* d = (Device::Impl*)m->dev;
    vkCmdBindDescriptorSets(m->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipelineLayout, 0, 1,
                            &d->bindlessSet, 0, nullptr);
}

void CommandList::BindStorageBuffer(Buffer ssbo, uint32_t slot) {
    // 实例环形 SSBO 数组槽：每个合批器（视口）固定占一槽；槽位一经绑定帧内不再
    // 改写 → 无 UPDATE_AFTER_BIND 在用竞争（仅缓冲对象变化时重写该槽）。
    auto* d = (Device::Impl*)m->dev;
    LEMON_ASSERT(slot < kRingSsboSlots, "instance ring slot out of range");
    LEMON_ASSERT(ssbo.IsValid(), "invalid storage buffer");
    if (d->boundStorageBufferIds[slot] == ssbo.id) return;
    VkDescriptorBufferInfo info{};
    info.buffer = d->buffers[ssbo.id - 1].buf;
    info.offset = 0;
    info.range = VK_WHOLE_SIZE;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = d->bindlessSet;
    write.dstBinding = 2;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &info;
    vkUpdateDescriptorSets(d->device, 1, &write, 0, nullptr);
    d->boundStorageBufferIds[slot] = ssbo.id;
}

void CommandList::SetViewportScissor(uint32_t w, uint32_t h) {
    VkViewport vp{0, 0, (float)w, (float)h, 0.0f, 1.0f};
    vkCmdSetViewport(m->cmd, 0, 1, &vp);
    VkRect2D scissor{{0, 0}, {w, h}};
    vkCmdSetScissor(m->cmd, 0, 1, &scissor);
}

void CommandList::SetViewportScissorRect(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    VkViewport vp{(float)x, (float)y, (float)w, (float)h, 0.0f, 1.0f};
    vkCmdSetViewport(m->cmd, 0, 1, &vp);
    VkRect2D scissor{{(int32_t)x, (int32_t)y}, {w, h}};
    vkCmdSetScissor(m->cmd, 0, 1, &scissor);
}

void CommandList::ClearRegion(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              const float clearColor[4]) {
    // 动态渲染块内合法：vkCmdClearAttachments 作用于当前 render pass 实例的
    // attachment 0（M13 批① letterbox = 黑底 + 内区场景清屏色）
    if (w == 0 || h == 0) return;
    VkClearAttachment att{};
    att.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    att.colorAttachment = 0;
    att.clearValue.color.float32[0] = clearColor[0];
    att.clearValue.color.float32[1] = clearColor[1];
    att.clearValue.color.float32[2] = clearColor[2];
    att.clearValue.color.float32[3] = clearColor[3];
    VkClearRect rect{};
    rect.rect = {{(int32_t)x, (int32_t)y}, {w, h}};
    rect.baseArrayLayer = 0;
    rect.layerCount = 1;
    vkCmdClearAttachments(m->cmd, 1, &att, 1, &rect);
}

void CommandList::PushConstants(const void* data, uint32_t size) {
    LEMON_ASSERT(size <= kMaxPushConstants, "push constant too large");
    vkCmdPushConstants(m->cmd, ((Device::Impl*)m->dev)->pipelineLayout,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, size, data);
}

void CommandList::DrawQuadInstances(uint32_t instanceCount, uint32_t baseInstance) {
    // baseInstance 由调用方经 push constant 传入着色器（SSBO 下标偏移）；
    // vkDrawIndexed 的 firstInstance 恒 0 —— 规避个别驱动 baseInstance 怪癖
    (void)baseInstance;
    vkCmdDrawIndexed(m->cmd, 6, instanceCount, 0, 0, 0);
}

} // namespace lemon::rhi

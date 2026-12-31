// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#include "odin_vulkan_core.h"
#include "odin_gfx_config.h"
#include "odin_rcas_pass.h"
#include "zerofg/zerofg.h"

#include <android/log.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#define VKL_TAG "OdinHubVulkan"
#define VKL_LOGI(...) __android_log_print(ANDROID_LOG_INFO, VKL_TAG, __VA_ARGS__)
#define VKL_LOGW(...) __android_log_print(ANDROID_LOG_WARN, VKL_TAG, __VA_ARGS__)
#define VKL_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, VKL_TAG, __VA_ARGS__)

namespace odinhub {

namespace {

// Android VK_ANDROID_native_buffer extension constants (not in standard NDK vulkan_core.h)
constexpr VkStructureType kVkStructureTypeNativeBufferAndroid = static_cast<VkStructureType>(1000010000);
using PFN_vkQueueSignalReleaseImageANDROID = VkResult(VKAPI_PTR*)(
    VkQueue queue, uint32_t waitSemaphoreCount, const VkSemaphore* pWaitSemaphores,
    VkImage image, int* pNativeFenceFd);

std::mutex g_mutex;
PFN_vkCreateInstance g_hal_base_create_instance = nullptr;
PFN_vkGetInstanceProcAddr g_hal_base_gipa = nullptr;

struct InstanceDispatch {
    VkInstance instance = VK_NULL_HANDLE;
    uint32_t api_version = VK_API_VERSION_1_0;
    bool is_hal = false;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr = nullptr;
    PFN_vkDestroyInstance DestroyInstance = nullptr;
    PFN_vkCreateDevice CreateDevice = nullptr;
    PFN_vkEnumeratePhysicalDevices EnumeratePhysicalDevices = nullptr;
    PFN_vkEnumeratePhysicalDeviceGroups EnumeratePhysicalDeviceGroups = nullptr;
    PFN_vkGetPhysicalDeviceProperties GetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceProperties2 GetPhysicalDeviceProperties2 = nullptr;
    PFN_vkGetPhysicalDeviceFeatures GetPhysicalDeviceFeatures = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 GetPhysicalDeviceFeatures2 = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties GetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties GetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceFormatProperties2 GetPhysicalDeviceFormatProperties2 = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties EnumerateDeviceExtensionProperties = nullptr;
};

struct WorkingImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct FrameSlot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquire_sem = VK_NULL_HANDLE;
    VkSemaphore present_sem = VK_NULL_HANDLE;
    VkSemaphore chain_sem = VK_NULL_HANDLE;
    bool submitted = false;
};

struct SwapchainRuntime {
    static constexpr uint32_t kNumSlots = 6;
    static constexpr uint32_t kZeroFgContexts = 4;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D extent{};
    std::vector<VkImage> swap_images;

    bool initialized = false;
    bool failed = false;
    uint32_t queue_family = 0;

    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    FrameSlot slots[kNumSlots] = {};
    uint32_t slot_cursor = 0;

    WorkingImage history[2] = {};
    WorkingImage rcas_out{};
    WorkingImage gen_out{};
    int curr_hist_idx = 0;
    bool has_prev = false;
    uint64_t frame_seq = 0;
    uint64_t last_real_present_ns = 0;
    double smoothed_frame_ns = 33333333.0;
    uint64_t last_telemetry_ms = 0;

    OdinRcasPass rcas;
    std::unique_ptr<zerofg::Interpolator> zerofg;
    bool zerofg_attempted = false;
    uint32_t zerofg_ctx_cursor = 0;

    GraphicsTelemetry telemetry;
};

struct HalImageInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

struct HalRcasRuntime {
    static constexpr uint32_t kNumSlots = 4;
    bool initialized = false;
    bool failed = false;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t queue_family = 0;
    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    FrameSlot slots[kNumSlots] = {};
    uint32_t slot_cursor = 0;
    WorkingImage in_img{};
    WorkingImage out_img{};
    OdinRcasPass rcas;
    GraphicsTelemetry telemetry;
    uint64_t last_telemetry_ms = 0;
};

struct DeviceDispatch {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    InstanceDispatch* inst = nullptr;
    zerofg::Capabilities zfg_caps{};
    std::string device_name;

    PFN_vkGetDeviceProcAddr GetDeviceProcAddr = nullptr;
    PFN_vkDestroyDevice DestroyDevice = nullptr;
    PFN_vkDeviceWaitIdle DeviceWaitIdle = nullptr;
    PFN_vkGetDeviceQueue GetDeviceQueue = nullptr;
    PFN_vkGetDeviceQueue2 GetDeviceQueue2 = nullptr;

    PFN_vkCreateSwapchainKHR CreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR DestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR AcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR QueuePresentKHR = nullptr;
    PFN_vkQueueSignalReleaseImageANDROID QueueSignalReleaseImageANDROID = nullptr;

    PFN_vkCreateImage CreateImage = nullptr;
    PFN_vkDestroyImage DestroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements GetImageMemoryRequirements = nullptr;
    PFN_vkAllocateMemory AllocateMemory = nullptr;
    PFN_vkFreeMemory FreeMemory = nullptr;
    PFN_vkBindImageMemory BindImageMemory = nullptr;
    PFN_vkCreateImageView CreateImageView = nullptr;
    PFN_vkDestroyImageView DestroyImageView = nullptr;

    PFN_vkCreateCommandPool CreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool DestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers AllocateCommandBuffers = nullptr;
    PFN_vkResetCommandBuffer ResetCommandBuffer = nullptr;
    PFN_vkBeginCommandBuffer BeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer EndCommandBuffer = nullptr;
    PFN_vkCreateFence CreateFence = nullptr;
    PFN_vkDestroyFence DestroyFence = nullptr;
    PFN_vkWaitForFences WaitForFences = nullptr;
    PFN_vkResetFences ResetFences = nullptr;
    PFN_vkCreateSemaphore CreateSemaphore = nullptr;
    PFN_vkDestroySemaphore DestroySemaphore = nullptr;

    PFN_vkCmdPipelineBarrier CmdPipelineBarrier = nullptr;
    PFN_vkCmdBlitImage CmdBlitImage = nullptr;
    PFN_vkCmdCopyImage CmdCopyImage = nullptr;
    PFN_vkQueueSubmit QueueSubmit = nullptr;

    std::unordered_map<VkQueue, uint32_t> queue_families;
    std::unordered_map<VkSwapchainKHR, std::unique_ptr<SwapchainRuntime>> swapchains;
    std::unordered_map<VkImage, HalImageInfo> hal_swapchain_images;
    HalRcasRuntime hal_rcas;
    LiveConfigWatcher config_watcher;
};

// Handle-keyed maps (works in BOTH Android HAL HMI where loader overwrites dispatch vtbl AND VkLayer!).
std::unordered_map<VkInstance, std::unique_ptr<InstanceDispatch>> g_instances;
std::unordered_map<VkPhysicalDevice, InstanceDispatch*> g_phys_to_inst;
std::unordered_map<VkDevice, std::unique_ptr<DeviceDispatch>> g_devices;
std::unordered_map<VkQueue, DeviceDispatch*> g_queue_to_dev;

thread_local PFN_vkGetInstanceProcAddr tl_zerofg_gipa = nullptr;
thread_local PFN_vkGetDeviceProcAddr tl_zerofg_gdpa = nullptr;
thread_local VkDevice tl_zerofg_device = VK_NULL_HANDLE;

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL ZeroFgProcAddrThunk(VkInstance instance, const char* pName) {
    if (pName && std::strcmp(pName, "vkGetDeviceProcAddr") == 0 && tl_zerofg_gdpa) {
        return reinterpret_cast<PFN_vkVoidFunction>(tl_zerofg_gdpa);
    }
    if (tl_zerofg_gipa) {
        PFN_vkVoidFunction fn = tl_zerofg_gipa(instance, pName);
        if (fn) return fn;
    }
    if (tl_zerofg_gdpa && tl_zerofg_device) {
        return tl_zerofg_gdpa(tl_zerofg_device, pName);
    }
    return nullptr;
}

InstanceDispatch* FindInstance(VkInstance instance) {
    auto it = g_instances.find(instance);
    if (it != g_instances.end()) return it->second.get();
    if (g_instances.size() == 1) return g_instances.begin()->second.get();
    return nullptr;
}

InstanceDispatch* FindInstanceForPhys(VkPhysicalDevice phys) {
    auto pit = g_phys_to_inst.find(phys);
    if (pit != g_phys_to_inst.end()) return pit->second;
    if (g_instances.size() == 1) return g_instances.begin()->second.get();
    return nullptr;
}

DeviceDispatch* FindDevice(VkDevice device) {
    auto it = g_devices.find(device);
    if (it != g_devices.end()) return it->second.get();
    if (g_devices.size() == 1) return g_devices.begin()->second.get();
    return nullptr;
}

DeviceDispatch* FindDeviceForQueue(VkQueue queue) {
    auto qit = g_queue_to_dev.find(queue);
    if (qit != g_queue_to_dev.end()) return qit->second;
    if (g_devices.size() == 1) return g_devices.begin()->second.get();
    return nullptr;
}

uint32_t FindMemoryType(DeviceDispatch* dd, uint32_t type_bits, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp{};
    dd->inst->GetPhysicalDeviceMemoryProperties(dd->physical_device, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((type_bits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & props) == props)) {
            return i;
        }
    }
    return UINT32_MAX;
}

void DestroyWorkingImage(DeviceDispatch* dd, WorkingImage& img) {
    if (img.view) dd->DestroyImageView(dd->device, img.view, nullptr);
    if (img.image) dd->DestroyImage(dd->device, img.image, nullptr);
    if (img.memory) dd->FreeMemory(dd->device, img.memory, nullptr);
    img = WorkingImage{};
}

bool CreateWorkingImage(DeviceDispatch* dd, uint32_t w, uint32_t h, VkFormat fmt, WorkingImage& out) {
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (dd->CreateImage(dd->device, &ici, nullptr, &out.image) != VK_SUCCESS) return false;

    VkMemoryRequirements mr{};
    dd->GetImageMemoryRequirements(dd->device, out.image, &mr);
    uint32_t mem_idx = FindMemoryType(dd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mem_idx == UINT32_MAX) {
        DestroyWorkingImage(dd, out);
        return false;
    }

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mem_idx;
    if (dd->AllocateMemory(dd->device, &mai, nullptr, &out.memory) != VK_SUCCESS) {
        DestroyWorkingImage(dd, out);
        return false;
    }
    if (dd->BindImageMemory(dd->device, out.image, out.memory, 0) != VK_SUCCESS) {
        DestroyWorkingImage(dd, out);
        return false;
    }

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = out.image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = fmt;
    ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (dd->CreateImageView(dd->device, &ivci, nullptr, &out.view) != VK_SUCCESS) {
        DestroyWorkingImage(dd, out);
        return false;
    }

    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    out.format = fmt;
    out.width = w;
    out.height = h;
    return true;
}

void BarrierImage(DeviceDispatch* dd,
                  VkCommandBuffer cmd,
                  VkImage image,
                  VkImageLayout old_layout,
                  VkImageLayout new_layout) {
    if (old_layout == new_layout) return;
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = old_layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    dd->CmdPipelineBarrier(cmd,
                           VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           0, 0, nullptr, 0, nullptr, 1, &b);
}

void BlitFull(DeviceDispatch* dd, VkCommandBuffer cmd, VkImage src, VkImage dst, uint32_t w, uint32_t h) {
    VkImageBlit region{};
    region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.srcOffsets[1] = {static_cast<int32_t>(w), static_cast<int32_t>(h), 1};
    region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.dstOffsets[1] = {static_cast<int32_t>(w), static_cast<int32_t>(h), 1};
    dd->CmdBlitImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     1, &region, VK_FILTER_NEAREST);
}

void DestroyHalRcasRuntime(DeviceDispatch* dd, HalRcasRuntime& rt) {
    if (!dd) return;
    if (dd->DeviceWaitIdle && rt.initialized) dd->DeviceWaitIdle(dd->device);
    rt.rcas.Destroy();
    DestroyWorkingImage(dd, rt.in_img);
    DestroyWorkingImage(dd, rt.out_img);
    for (auto& s : rt.slots) {
        if (s.fence) dd->DestroyFence(dd->device, s.fence, nullptr);
        if (s.chain_sem) dd->DestroySemaphore(dd->device, s.chain_sem, nullptr);
        s = FrameSlot{};
    }
    if (rt.cmd_pool) dd->DestroyCommandPool(dd->device, rt.cmd_pool, nullptr);
    rt.cmd_pool = VK_NULL_HANDLE;
    rt.initialized = false;
    rt.width = 0;
    rt.height = 0;
}

bool EnsureHalRcasRuntime(DeviceDispatch* dd, uint32_t w, uint32_t h, uint32_t queue_family) {
    HalRcasRuntime& rt = dd->hal_rcas;
    if (rt.failed) return false;
    if (w < 64 || h < 64) return false;
    if (rt.initialized && rt.width == w && rt.height == h && rt.queue_family == queue_family) return true;
    if (rt.initialized) DestroyHalRcasRuntime(dd, rt);

    // Verify queue_family supports both GRAPHICS (for blit) and COMPUTE (for FSR1 RCAS).
    if (dd->inst && dd->inst->GetPhysicalDeviceQueueFamilyProperties) {
        uint32_t qcount = 0;
        dd->inst->GetPhysicalDeviceQueueFamilyProperties(dd->physical_device, &qcount, nullptr);
        if (queue_family < qcount) {
            std::vector<VkQueueFamilyProperties> qprops(qcount);
            dd->inst->GetPhysicalDeviceQueueFamilyProperties(dd->physical_device, &qcount, qprops.data());
            const VkQueueFlags req = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
            if ((qprops[queue_family].queueFlags & req) != req) {
                VKL_LOGW("HAL FSR1 RCAS skipped: queue family %u lacks graphics+compute (flags=0x%x)",
                         queue_family, qprops[queue_family].queueFlags);
                rt.failed = true;
                return false;
            }
        }
    }

    rt.queue_family = queue_family;
    rt.width = w;
    rt.height = h;

    VkCommandPoolCreateInfo cp_ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                  VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, queue_family};
    if (dd->CreateCommandPool(dd->device, &cp_ci, nullptr, &rt.cmd_pool) != VK_SUCCESS) {
        rt.failed = true;
        return false;
    }

    VkCommandBuffer cmds[HalRcasRuntime::kNumSlots] = {};
    VkCommandBufferAllocateInfo cb_ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                      rt.cmd_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, HalRcasRuntime::kNumSlots};
    if (dd->AllocateCommandBuffers(dd->device, &cb_ai, cmds) != VK_SUCCESS) {
        DestroyHalRcasRuntime(dd, rt);
        rt.failed = true;
        return false;
    }

    VkFenceCreateInfo f_ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};
    VkSemaphoreCreateInfo s_ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    for (uint32_t i = 0; i < HalRcasRuntime::kNumSlots; ++i) {
        rt.slots[i].cmd = cmds[i];
        if (dd->CreateFence(dd->device, &f_ci, nullptr, &rt.slots[i].fence) != VK_SUCCESS ||
            dd->CreateSemaphore(dd->device, &s_ci, nullptr, &rt.slots[i].chain_sem) != VK_SUCCESS) {
            DestroyHalRcasRuntime(dd, rt);
            rt.failed = true;
            return false;
        }
    }

    if (!CreateWorkingImage(dd, w, h, VK_FORMAT_R8G8B8A8_UNORM, rt.in_img) ||
        !CreateWorkingImage(dd, w, h, VK_FORMAT_R8G8B8A8_UNORM, rt.out_img) ||
        !rt.rcas.Init(dd->device, dd->GetDeviceProcAddr)) {
        DestroyHalRcasRuntime(dd, rt);
        rt.failed = true;
        return false;
    }

    rt.initialized = true;
    rt.telemetry.rcas_ready = true;
    rt.telemetry.backend_name = "AdrenoHAL-FSR1-RCAS";
    VKL_LOGI("HAL FSR1 RCAS runtime ready (%ux%u on %s)", w, h, dd->device_name.c_str());
    return true;
}

void DestroySwapchainRuntime(DeviceDispatch* dd, SwapchainRuntime* rt) {
    if (!dd || !rt) return;
    if (dd->DeviceWaitIdle) dd->DeviceWaitIdle(dd->device);
    rt->zerofg.reset();
    rt->rcas.Destroy();
    DestroyWorkingImage(dd, rt->history[0]);
    DestroyWorkingImage(dd, rt->history[1]);
    DestroyWorkingImage(dd, rt->rcas_out);
    DestroyWorkingImage(dd, rt->gen_out);
    for (auto& s : rt->slots) {
        if (s.fence) dd->DestroyFence(dd->device, s.fence, nullptr);
        if (s.acquire_sem) dd->DestroySemaphore(dd->device, s.acquire_sem, nullptr);
        if (s.present_sem) dd->DestroySemaphore(dd->device, s.present_sem, nullptr);
        if (s.chain_sem) dd->DestroySemaphore(dd->device, s.chain_sem, nullptr);
        s = FrameSlot{};
    }
    if (rt->cmd_pool) dd->DestroyCommandPool(dd->device, rt->cmd_pool, nullptr);
    rt->cmd_pool = VK_NULL_HANDLE;
    rt->initialized = false;
}

bool EnsureSwapchainRuntime(DeviceDispatch* dd, SwapchainRuntime* rt, uint32_t queue_family, const GraphicsConfig& cfg) {
    if (rt->failed) return false;
    if (rt->extent.width < 64 || rt->extent.height < 64) return false;

    if (!rt->initialized) {
        rt->queue_family = queue_family;

        VkCommandPoolCreateInfo cp_ci{};
        cp_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cp_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cp_ci.queueFamilyIndex = queue_family;
        if (dd->CreateCommandPool(dd->device, &cp_ci, nullptr, &rt->cmd_pool) != VK_SUCCESS) {
            rt->failed = true;
            return false;
        }

        VkCommandBuffer cmds[SwapchainRuntime::kNumSlots] = {};
        VkCommandBufferAllocateInfo cb_ai{};
        cb_ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cb_ai.commandPool = rt->cmd_pool;
        cb_ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cb_ai.commandBufferCount = SwapchainRuntime::kNumSlots;
        if (dd->AllocateCommandBuffers(dd->device, &cb_ai, cmds) != VK_SUCCESS) {
            DestroySwapchainRuntime(dd, rt);
            rt->failed = true;
            return false;
        }

        VkFenceCreateInfo f_ci{};
        f_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        f_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkSemaphoreCreateInfo s_ci{};
        s_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        for (uint32_t i = 0; i < SwapchainRuntime::kNumSlots; ++i) {
            rt->slots[i].cmd = cmds[i];
            if (dd->CreateFence(dd->device, &f_ci, nullptr, &rt->slots[i].fence) != VK_SUCCESS ||
                dd->CreateSemaphore(dd->device, &s_ci, nullptr, &rt->slots[i].acquire_sem) != VK_SUCCESS ||
                dd->CreateSemaphore(dd->device, &s_ci, nullptr, &rt->slots[i].present_sem) != VK_SUCCESS ||
                dd->CreateSemaphore(dd->device, &s_ci, nullptr, &rt->slots[i].chain_sem) != VK_SUCCESS) {
                DestroySwapchainRuntime(dd, rt);
                rt->failed = true;
                return false;
            }
        }

        const uint32_t w = rt->extent.width;
        const uint32_t h = rt->extent.height;
        const VkFormat work_fmt = VK_FORMAT_R8G8B8A8_UNORM;
        if (!CreateWorkingImage(dd, w, h, work_fmt, rt->history[0]) ||
            !CreateWorkingImage(dd, w, h, work_fmt, rt->history[1]) ||
            !CreateWorkingImage(dd, w, h, work_fmt, rt->rcas_out) ||
            !CreateWorkingImage(dd, w, h, work_fmt, rt->gen_out)) {
            DestroySwapchainRuntime(dd, rt);
            rt->failed = true;
            return false;
        }

        rt->telemetry.rcas_ready = rt->rcas.Init(dd->device, dd->GetDeviceProcAddr);
        rt->initialized = true;
        VKL_LOGI("Swapchain runtime ready (%ux%u, fmt=%d, swapImages=%zu, rcas=%d)",
                 w, h, rt->format, rt->swap_images.size(), rt->telemetry.rcas_ready ? 1 : 0);
    }

    if (cfg.zerofg_enabled && !rt->zerofg && !rt->zerofg_attempted) {
        rt->zerofg_attempted = true;
        if (dd->zfg_caps.effective_api_version >= VK_API_VERSION_1_3 &&
            dd->zfg_caps.synchronization2_enabled &&
            dd->zfg_caps.shader_storage_image_extended_formats_enabled) {

            tl_zerofg_gipa = dd->inst->GetInstanceProcAddr;
            tl_zerofg_gdpa = dd->GetDeviceProcAddr;
            tl_zerofg_device = dd->device;

            zerofg::CreateInfo zci{};
            zci.vulkan.instance = dd->inst->instance;
            zci.vulkan.physical_device = dd->physical_device;
            zci.vulkan.device = dd->device;
            zci.vulkan.get_instance_proc_addr = ZeroFgProcAddrThunk;
            zci.mode = zerofg::Mode::kReallyZero;
            zci.backend = zerofg::Backend::kAuto;
            zci.frame_context_count = SwapchainRuntime::kZeroFgContexts;
            zci.capabilities = dd->zfg_caps;

            zerofg::Status zst = zerofg::Status::kUnsupported;
            auto interp = zerofg::Interpolator::Create(zci, &zst);
            if (!interp) {
                zci.backend = zerofg::Backend::kCompat;
                interp = zerofg::Interpolator::Create(zci, &zst);
            }
            if (interp) {
                zerofg::Status rst = interp->Resize(rt->extent.width, rt->extent.height,
                                                    VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM);
                if (rst == zerofg::Status::kSuccess) {
                    rt->zerofg = std::move(interp);
                    rt->telemetry.zerofg_ready = true;
                    rt->telemetry.backend_name = "ZeroFG-v1.3+Adreno";
                    VKL_LOGI("ZeroFG v1.3 initialized on %s (%ux%u)",
                             dd->device_name.c_str(), rt->extent.width, rt->extent.height);
                } else {
                    rt->telemetry.last_error = "ZeroFG Resize failed (" + std::to_string(static_cast<int>(rst)) + ")";
                    VKL_LOGW("%s", rt->telemetry.last_error.c_str());
                }
            } else {
                rt->telemetry.last_error = "ZeroFG Create failed (" + std::to_string(static_cast<int>(zst)) + ")";
                VKL_LOGW("%s", rt->telemetry.last_error.c_str());
            }

            tl_zerofg_gipa = nullptr;
            tl_zerofg_gdpa = nullptr;
            tl_zerofg_device = VK_NULL_HANDLE;
        } else {
            rt->telemetry.last_error = "Vulkan 1.3/sync2/extStorageFmt unavailable on device";
            VKL_LOGW("ZeroFG disabled: %s", rt->telemetry.last_error.c_str());
        }
    }

    return rt->initialized;
}

FrameSlot& AcquireSlot(DeviceDispatch* dd, SwapchainRuntime* rt) {
    FrameSlot& slot = rt->slots[rt->slot_cursor % SwapchainRuntime::kNumSlots];
    rt->slot_cursor++;
    if (slot.submitted) {
        dd->WaitForFences(dd->device, 1, &slot.fence, VK_TRUE, 250'000'000ULL);
        slot.submitted = false;
    }
    dd->ResetFences(dd->device, 1, &slot.fence);
    dd->ResetCommandBuffer(slot.cmd, 0);
    return slot;
}

// =========================================================================
// Vulkan Hook Implementations
// =========================================================================

VkResult CreateInstanceInternal(const VkInstanceCreateInfo* pCreateInfo,
                                const VkAllocationCallbacks* pAllocator,
                                VkInstance* pInstance,
                                bool is_hal) {
    if (!pCreateInfo || !pInstance) return VK_ERROR_INITIALIZATION_FAILED;

    PFN_vkGetInstanceProcAddr next_gipa = nullptr;
    PFN_vkCreateInstance next_create = nullptr;

    if (is_hal) {
        next_gipa = g_hal_base_gipa;
        next_create = g_hal_base_create_instance;
        if (!next_create && next_gipa) {
            next_create = reinterpret_cast<PFN_vkCreateInstance>(next_gipa(VK_NULL_HANDLE, "vkCreateInstance"));
        }
    } else {
        VkLayerInstanceCreateInfo* layer_info = const_cast<VkLayerInstanceCreateInfo*>(
            reinterpret_cast<const VkLayerInstanceCreateInfo*>(pCreateInfo->pNext));
        while (layer_info &&
               (layer_info->sType != VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO ||
                layer_info->function != VK_LAYER_LINK_INFO)) {
            layer_info = const_cast<VkLayerInstanceCreateInfo*>(
                reinterpret_cast<const VkLayerInstanceCreateInfo*>(layer_info->pNext));
        }
        if (layer_info && layer_info->u.pLayerInfo) {
            next_gipa = layer_info->u.pLayerInfo->pfnNextGetInstanceProcAddr;
            layer_info->u.pLayerInfo = layer_info->u.pLayerInfo->pNext;
        }
        if (next_gipa) {
            next_create = reinterpret_cast<PFN_vkCreateInstance>(next_gipa(VK_NULL_HANDLE, "vkCreateInstance"));
        }
    }

    if (!next_gipa || !next_create) {
        VKL_LOGE("CreateInstanceInternal: missing next_gipa/next_create (is_hal=%d)", is_hal ? 1 : 0);
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkInstanceCreateInfo mod_ci = *pCreateInfo;
    VkApplicationInfo mod_app{};
    uint32_t effective_inst_ver = pCreateInfo->pApplicationInfo ? pCreateInfo->pApplicationInfo->apiVersion : VK_API_VERSION_1_0;

    if (!is_hal) {
        uint32_t loader_ver = VK_API_VERSION_1_0;
        auto enum_ver = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
            next_gipa(VK_NULL_HANDLE, "vkEnumerateInstanceVersion"));
        if (enum_ver) enum_ver(&loader_ver);
        if (loader_ver >= VK_API_VERSION_1_3 && effective_inst_ver < VK_API_VERSION_1_3) {
            if (pCreateInfo->pApplicationInfo) mod_app = *pCreateInfo->pApplicationInfo;
            else mod_app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
            mod_app.apiVersion = VK_API_VERSION_1_3;
            mod_ci.pApplicationInfo = &mod_app;
            effective_inst_ver = VK_API_VERSION_1_3;
        }
    }

    VkResult res = next_create(&mod_ci, pAllocator, pInstance);
    if (res != VK_SUCCESS && mod_ci.pApplicationInfo == &mod_app) {
        effective_inst_ver = pCreateInfo->pApplicationInfo ? pCreateInfo->pApplicationInfo->apiVersion : VK_API_VERSION_1_0;
        res = next_create(pCreateInfo, pAllocator, pInstance);
    }
    if (res != VK_SUCCESS) return res;

    auto id = std::make_unique<InstanceDispatch>();
    id->instance = *pInstance;
    id->api_version = effective_inst_ver;
    id->is_hal = is_hal;
    id->GetInstanceProcAddr = next_gipa;
#define LOAD_INST(name) id->name = reinterpret_cast<PFN_vk##name>(next_gipa(*pInstance, "vk" #name))
    LOAD_INST(DestroyInstance);
    LOAD_INST(CreateDevice);
    LOAD_INST(EnumeratePhysicalDevices);
    LOAD_INST(EnumeratePhysicalDeviceGroups);
    LOAD_INST(GetPhysicalDeviceProperties);
    LOAD_INST(GetPhysicalDeviceProperties2);
    LOAD_INST(GetPhysicalDeviceFeatures);
    LOAD_INST(GetPhysicalDeviceFeatures2);
    LOAD_INST(GetPhysicalDeviceMemoryProperties);
    LOAD_INST(GetPhysicalDeviceQueueFamilyProperties);
    LOAD_INST(GetPhysicalDeviceSurfaceCapabilitiesKHR);
    LOAD_INST(GetPhysicalDeviceFormatProperties2);
    LOAD_INST(EnumerateDeviceExtensionProperties);
#undef LOAD_INST

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_instances[*pInstance] = std::move(id);
    }
    VKL_LOGI("Instance created (%s, api=%u.%u.%u)",
             is_hal ? "Android-HAL-HMI" : "VkLayer",
             VK_API_VERSION_MAJOR(effective_inst_ver),
             VK_API_VERSION_MINOR(effective_inst_ver),
             VK_API_VERSION_PATCH(effective_inst_ver));
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL HookCreateInstance(const VkInstanceCreateInfo* pCreateInfo,
                                                  const VkAllocationCallbacks* pAllocator,
                                                  VkInstance* pInstance) {
    return CreateInstanceInternal(pCreateInfo, pAllocator, pInstance, false);
}

VKAPI_ATTR VkResult VKAPI_CALL HookEnumeratePhysicalDevices(VkInstance instance,
                                                            uint32_t* pPhysicalDeviceCount,
                                                            VkPhysicalDevice* pPhysicalDevices) {
    InstanceDispatch* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        inst = FindInstance(instance);
    }
    if (!inst || !inst->EnumeratePhysicalDevices) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = inst->EnumeratePhysicalDevices(instance, pPhysicalDeviceCount, pPhysicalDevices);
    if ((res == VK_SUCCESS || res == VK_INCOMPLETE) && pPhysicalDevices && pPhysicalDeviceCount) {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (uint32_t i = 0; i < *pPhysicalDeviceCount; ++i) {
            g_phys_to_inst[pPhysicalDevices[i]] = inst;
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL HookEnumeratePhysicalDeviceGroups(
        VkInstance instance,
        uint32_t* pPhysicalDeviceGroupCount,
        VkPhysicalDeviceGroupProperties* pPhysicalDeviceGroupProperties) {
    InstanceDispatch* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        inst = FindInstance(instance);
    }
    if (!inst || !inst->EnumeratePhysicalDeviceGroups) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = inst->EnumeratePhysicalDeviceGroups(instance, pPhysicalDeviceGroupCount, pPhysicalDeviceGroupProperties);
    if ((res == VK_SUCCESS || res == VK_INCOMPLETE) && pPhysicalDeviceGroupProperties && pPhysicalDeviceGroupCount) {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (uint32_t g = 0; g < *pPhysicalDeviceGroupCount; ++g) {
            for (uint32_t d = 0; d < pPhysicalDeviceGroupProperties[g].physicalDeviceCount; ++d) {
                g_phys_to_inst[pPhysicalDeviceGroupProperties[g].physicalDevices[d]] = inst;
            }
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL HookEnumerateDeviceExtensionProperties(
        VkPhysicalDevice physicalDevice,
        const char* pLayerName,
        uint32_t* pPropertyCount,
        VkExtensionProperties* pProperties) {
    if (pLayerName && std::strcmp(pLayerName, "VK_LAYER_ODIN_graphics") == 0) {
        if (pPropertyCount) *pPropertyCount = 0;
        return VK_SUCCESS;
    }
    InstanceDispatch* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        inst = FindInstanceForPhys(physicalDevice);
    }
    if (inst && inst->EnumerateDeviceExtensionProperties) {
        return inst->EnumerateDeviceExtensionProperties(physicalDevice, pLayerName, pPropertyCount, pProperties);
    }
    return VK_ERROR_LAYER_NOT_PRESENT;
}

VKAPI_ATTR void VKAPI_CALL HookDestroyInstance(VkInstance instance, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroyInstance next_destroy = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_instances.find(instance);
        if (it != g_instances.end()) {
            InstanceDispatch* dying = it->second.get();
            for (auto pit = g_phys_to_inst.begin(); pit != g_phys_to_inst.end(); ) {
                if (pit->second == dying) pit = g_phys_to_inst.erase(pit);
                else ++pit;
            }
            next_destroy = it->second->DestroyInstance;
            g_instances.erase(it);
        }
    }
    if (next_destroy) next_destroy(instance, pAllocator);
}

VKAPI_ATTR VkResult VKAPI_CALL HookCreateDevice(VkPhysicalDevice physicalDevice,
                                                const VkDeviceCreateInfo* pCreateInfo,
                                                const VkAllocationCallbacks* pAllocator,
                                                VkDevice* pDevice) {
    if (!pCreateInfo || !pDevice) return VK_ERROR_INITIALIZATION_FAILED;

    InstanceDispatch* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        inst = FindInstanceForPhys(physicalDevice);
    }
    if (!inst) {
        VKL_LOGE("HookCreateDevice: unknown physicalDevice=%p", physicalDevice);
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    PFN_vkGetInstanceProcAddr next_gipa = inst->GetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr next_gdpa = nullptr;

    VkLayerDeviceCreateInfo* layer_info = nullptr;
    VkLayerDeviceLink* saved_layer_info = nullptr;
    if (!inst->is_hal) {
        layer_info = const_cast<VkLayerDeviceCreateInfo*>(
            reinterpret_cast<const VkLayerDeviceCreateInfo*>(pCreateInfo->pNext));
        while (layer_info &&
               (layer_info->sType != VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO ||
                layer_info->function != VK_LAYER_LINK_INFO)) {
            layer_info = const_cast<VkLayerDeviceCreateInfo*>(
                reinterpret_cast<const VkLayerDeviceCreateInfo*>(layer_info->pNext));
        }
        saved_layer_info = layer_info ? layer_info->u.pLayerInfo : nullptr;
        if (layer_info && layer_info->u.pLayerInfo) {
            next_gipa = layer_info->u.pLayerInfo->pfnNextGetInstanceProcAddr;
            next_gdpa = layer_info->u.pLayerInfo->pfnNextGetDeviceProcAddr;
            layer_info->u.pLayerInfo = layer_info->u.pLayerInfo->pNext;
        }
    }

    PFN_vkCreateDevice next_create = inst->is_hal ? inst->CreateDevice
        : reinterpret_cast<PFN_vkCreateDevice>(next_gipa(inst->instance, "vkCreateDevice"));
    if (!next_create && next_gipa) {
        next_create = reinterpret_cast<PFN_vkCreateDevice>(next_gipa(VK_NULL_HANDLE, "vkCreateDevice"));
    }
    if (!next_create) {
        VKL_LOGE("HookCreateDevice: next_create is null");
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkPhysicalDeviceProperties props{};
    if (inst->GetPhysicalDeviceProperties) inst->GetPhysicalDeviceProperties(physicalDevice, &props);
    uint32_t eff_api = std::min(props.apiVersion, inst->api_version);

    VkPhysicalDeviceFeatures avail_feats{};
    if (inst->GetPhysicalDeviceFeatures) inst->GetPhysicalDeviceFeatures(physicalDevice, &avail_feats);

    VkPhysicalDeviceVulkan13Features avail_13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features avail_12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    avail_12.pNext = &avail_13;
    VkPhysicalDeviceFeatures2 avail_f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    avail_f2.pNext = &avail_12;
    if (eff_api >= VK_API_VERSION_1_2 && inst->GetPhysicalDeviceFeatures2) {
        inst->GetPhysicalDeviceFeatures2(physicalDevice, &avail_f2);
    }

    VkPhysicalDeviceSubgroupProperties sg_props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceSubgroupSizeControlProperties sg_ctl_props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES};
    sg_props.pNext = &sg_ctl_props;
    VkPhysicalDeviceProperties2 props2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props2.pNext = &sg_props;
    if (eff_api >= VK_API_VERSION_1_1 && inst->GetPhysicalDeviceProperties2) {
        inst->GetPhysicalDeviceProperties2(physicalDevice, &props2);
    }

    VkDeviceCreateInfo mod_ci = *pCreateInfo;
    VkPhysicalDeviceFeatures mod_feats{};
    VkPhysicalDeviceVulkan13Features added_13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};

    bool sync2_enabled = false;
    bool ext_storage_enabled = false;
    bool fp16_enabled = false;

    if (!inst->is_hal) {
        bool has_f2_in_chain = false;
        bool has_13_in_chain = false;
        bool has_sync2_ext_in_chain = false;

        for (const VkBaseInStructure* n = reinterpret_cast<const VkBaseInStructure*>(pCreateInfo->pNext);
             n != nullptr; n = n->pNext) {
            if (n->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) {
                has_f2_in_chain = true;
                auto* f2 = reinterpret_cast<VkPhysicalDeviceFeatures2*>(const_cast<VkBaseInStructure*>(n));
                if (avail_feats.shaderStorageImageExtendedFormats) {
                    f2->features.shaderStorageImageExtendedFormats = VK_TRUE;
                }
                ext_storage_enabled = f2->features.shaderStorageImageExtendedFormats == VK_TRUE;
            } else if (n->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES) {
                has_13_in_chain = true;
                auto* f13 = reinterpret_cast<VkPhysicalDeviceVulkan13Features*>(const_cast<VkBaseInStructure*>(n));
                if (avail_13.synchronization2) f13->synchronization2 = VK_TRUE;
                sync2_enabled = f13->synchronization2 == VK_TRUE;
            } else if (n->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES) {
                has_sync2_ext_in_chain = true;
                auto* s2 = reinterpret_cast<VkPhysicalDeviceSynchronization2Features*>(const_cast<VkBaseInStructure*>(n));
                if (avail_13.synchronization2) s2->synchronization2 = VK_TRUE;
                sync2_enabled = s2->synchronization2 == VK_TRUE;
            } else if (n->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) {
                auto* f12 = reinterpret_cast<const VkPhysicalDeviceVulkan12Features*>(n);
                fp16_enabled = f12->shaderFloat16 == VK_TRUE;
            }
        }

        if (!has_f2_in_chain) {
            if (pCreateInfo->pEnabledFeatures) mod_feats = *pCreateInfo->pEnabledFeatures;
            if (avail_feats.shaderStorageImageExtendedFormats) {
                mod_feats.shaderStorageImageExtendedFormats = VK_TRUE;
            }
            ext_storage_enabled = mod_feats.shaderStorageImageExtendedFormats == VK_TRUE;
            mod_ci.pEnabledFeatures = &mod_feats;
        }

        if (eff_api >= VK_API_VERSION_1_3 && avail_13.synchronization2 && !has_13_in_chain && !has_sync2_ext_in_chain) {
            added_13.synchronization2 = VK_TRUE;
            added_13.pNext = const_cast<void*>(mod_ci.pNext);
            mod_ci.pNext = &added_13;
            sync2_enabled = true;
        }
    }

    VkResult res = next_create(physicalDevice, inst->is_hal ? pCreateInfo : &mod_ci, pAllocator, pDevice);
    if (res != VK_SUCCESS && !inst->is_hal) {
        if (layer_info && saved_layer_info) layer_info->u.pLayerInfo = saved_layer_info->pNext;
        sync2_enabled = false;
        ext_storage_enabled = pCreateInfo->pEnabledFeatures && pCreateInfo->pEnabledFeatures->shaderStorageImageExtendedFormats;
        res = next_create(physicalDevice, pCreateInfo, pAllocator, pDevice);
    }
    if (res != VK_SUCCESS) {
        VKL_LOGE("HookCreateDevice: failed (%d)", res);
        return res;
    }

    if (!next_gdpa) {
        next_gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(next_gipa(inst->instance, "vkGetDeviceProcAddr"));
    }

    auto dd = std::make_unique<DeviceDispatch>();
    dd->device = *pDevice;
    dd->physical_device = physicalDevice;
    dd->inst = inst;
    dd->device_name = props.deviceName;
    dd->GetDeviceProcAddr = next_gdpa;

    dd->zfg_caps.effective_api_version = eff_api;
    dd->zfg_caps.synchronization2_enabled = sync2_enabled;
    dd->zfg_caps.shader_storage_image_extended_formats_enabled = ext_storage_enabled;
    dd->zfg_caps.shader_float16_supported = avail_12.shaderFloat16 == VK_TRUE;
    dd->zfg_caps.shader_float16_enabled = fp16_enabled;
    dd->zfg_caps.subgroup_size = sg_props.subgroupSize;
    dd->zfg_caps.subgroup_supported_stages = sg_props.supportedStages;
    dd->zfg_caps.subgroup_supported_operations = sg_props.supportedOperations;
    dd->zfg_caps.subgroup_min_size = sg_ctl_props.minSubgroupSize;
    dd->zfg_caps.subgroup_max_size = sg_ctl_props.maxSubgroupSize;

#define LOAD_DEV(name) dd->name = reinterpret_cast<PFN_vk##name>(next_gdpa(*pDevice, "vk" #name))
    LOAD_DEV(DestroyDevice);
    LOAD_DEV(DeviceWaitIdle);
    LOAD_DEV(GetDeviceQueue);
    LOAD_DEV(GetDeviceQueue2);
    LOAD_DEV(CreateSwapchainKHR);
    LOAD_DEV(DestroySwapchainKHR);
    LOAD_DEV(GetSwapchainImagesKHR);
    LOAD_DEV(AcquireNextImageKHR);
    LOAD_DEV(QueuePresentKHR);
    dd->QueueSignalReleaseImageANDROID = reinterpret_cast<PFN_vkQueueSignalReleaseImageANDROID>(
        next_gdpa(*pDevice, "vkQueueSignalReleaseImageANDROID"));
    LOAD_DEV(CreateImage);
    LOAD_DEV(DestroyImage);
    LOAD_DEV(GetImageMemoryRequirements);
    LOAD_DEV(AllocateMemory);
    LOAD_DEV(FreeMemory);
    LOAD_DEV(BindImageMemory);
    LOAD_DEV(CreateImageView);
    LOAD_DEV(DestroyImageView);
    LOAD_DEV(CreateCommandPool);
    LOAD_DEV(DestroyCommandPool);
    LOAD_DEV(AllocateCommandBuffers);
    LOAD_DEV(ResetCommandBuffer);
    LOAD_DEV(BeginCommandBuffer);
    LOAD_DEV(EndCommandBuffer);
    LOAD_DEV(CreateFence);
    LOAD_DEV(DestroyFence);
    LOAD_DEV(WaitForFences);
    LOAD_DEV(ResetFences);
    LOAD_DEV(CreateSemaphore);
    LOAD_DEV(DestroySemaphore);
    LOAD_DEV(CmdPipelineBarrier);
    LOAD_DEV(CmdBlitImage);
    LOAD_DEV(CmdCopyImage);
    LOAD_DEV(QueueSubmit);
#undef LOAD_DEV

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_devices[*pDevice] = std::move(dd);
    }

    VKL_LOGI("Device created on %s (%s, api=%u.%u, sync2=%d, extFmt=%d)",
             props.deviceName, inst->is_hal ? "HAL-HMI" : "VkLayer",
             VK_API_VERSION_MAJOR(eff_api), VK_API_VERSION_MINOR(eff_api),
             sync2_enabled ? 1 : 0, ext_storage_enabled ? 1 : 0);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL HookDestroyDevice(VkDevice device, const VkAllocationCallbacks* pAllocator) {
    std::unique_ptr<DeviceDispatch> owned;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(device);
        if (it != g_devices.end()) {
            DeviceDispatch* dying = it->second.get();
            for (auto qit = g_queue_to_dev.begin(); qit != g_queue_to_dev.end(); ) {
                if (qit->second == dying) qit = g_queue_to_dev.erase(qit);
                else ++qit;
            }
            owned = std::move(it->second);
            g_devices.erase(it);
        }
    }
    if (owned) {
        DestroyHalRcasRuntime(owned.get(), owned->hal_rcas);
        for (auto& kv : owned->swapchains) {
            DestroySwapchainRuntime(owned.get(), kv.second.get());
        }
        owned->swapchains.clear();
        if (owned->DestroyDevice) owned->DestroyDevice(device, pAllocator);
    }
}

VKAPI_ATTR void VKAPI_CALL HookGetDeviceQueue(VkDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, VkQueue* pQueue) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd || !dd->GetDeviceQueue) return;
    dd->GetDeviceQueue(device, queueFamilyIndex, queueIndex, pQueue);
    if (pQueue && *pQueue) {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd->queue_families[*pQueue] = queueFamilyIndex;
        g_queue_to_dev[*pQueue] = dd;
    }
}

VKAPI_ATTR void VKAPI_CALL HookGetDeviceQueue2(VkDevice device, const VkDeviceQueueInfo2* pQueueInfo, VkQueue* pQueue) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd || !dd->GetDeviceQueue2) return;
    dd->GetDeviceQueue2(device, pQueueInfo, pQueue);
    if (pQueue && *pQueue && pQueueInfo) {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd->queue_families[*pQueue] = pQueueInfo->queueFamilyIndex;
        g_queue_to_dev[*pQueue] = dd;
    }
}

// Track Android swapchain VkImages created by libvulkan.so (marked by VkNativeBufferANDROID in pNext).
VKAPI_ATTR VkResult VKAPI_CALL HookCreateImage(VkDevice device,
                                               const VkImageCreateInfo* pCreateInfo,
                                               const VkAllocationCallbacks* pAllocator,
                                               VkImage* pImage) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd || !dd->CreateImage) return VK_ERROR_INITIALIZATION_FAILED;

    bool is_android_swapchain = false;
    if (dd->inst && dd->inst->is_hal && pCreateInfo) {
        for (const VkBaseInStructure* n = reinterpret_cast<const VkBaseInStructure*>(pCreateInfo->pNext);
             n != nullptr; n = n->pNext) {
            if (n->sType == kVkStructureTypeNativeBufferAndroid) {
                is_android_swapchain = true;
                break;
            }
        }
    }

    VkResult res = VK_ERROR_INITIALIZATION_FAILED;
    if (is_android_swapchain &&
        pCreateInfo->imageType == VK_IMAGE_TYPE_2D &&
        pCreateInfo->samples == VK_SAMPLE_COUNT_1_BIT &&
        pCreateInfo->mipLevels == 1 &&
        pCreateInfo->arrayLayers == 1) {
        VkImageCreateInfo mod = *pCreateInfo;
        mod.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        res = dd->CreateImage(device, &mod, pAllocator, pImage);
        bool can_transfer = (res == VK_SUCCESS);
        if (res != VK_SUCCESS) {
            res = dd->CreateImage(device, pCreateInfo, pAllocator, pImage);
            const VkImageUsageFlags need = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            can_transfer = (res == VK_SUCCESS) && ((pCreateInfo->usage & need) == need);
        }
        if (can_transfer && pImage && *pImage) {
            std::lock_guard<std::mutex> lock(g_mutex);
            dd->hal_swapchain_images[*pImage] = {pCreateInfo->extent.width, pCreateInfo->extent.height, pCreateInfo->format};
        }
        return res;
    }

    return dd->CreateImage(device, pCreateInfo, pAllocator, pImage);
}

VKAPI_ATTR void VKAPI_CALL HookDestroyImage(VkDevice device, VkImage image, const VkAllocationCallbacks* pAllocator) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
        if (dd && image) dd->hal_swapchain_images.erase(image);
    }
    if (dd && dd->DestroyImage) dd->DestroyImage(device, image, pAllocator);
}

// Android HAL present hook: called by libvulkan.so right before SurfaceFlinger queues the frame.
// Runs AMD FSR1 RCAS in-place when enabled in Odin Hub; direct passthrough when disabled.
VKAPI_ATTR VkResult VKAPI_CALL HookQueueSignalReleaseImageANDROID(
        VkQueue queue,
        uint32_t waitSemaphoreCount,
        const VkSemaphore* pWaitSemaphores,
        VkImage image,
        int* pNativeFenceFd) {
    DeviceDispatch* dd = nullptr;
    uint32_t queue_family = 0;
    HalImageInfo info{};
    bool has_info = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDeviceForQueue(queue);
        if (dd) {
            auto qit = dd->queue_families.find(queue);
            if (qit != dd->queue_families.end()) queue_family = qit->second;
            auto iit = dd->hal_swapchain_images.find(image);
            if (iit != dd->hal_swapchain_images.end()) {
                info = iit->second;
                has_info = true;
            }
        }
    }
    if (!dd || !dd->QueueSignalReleaseImageANDROID) return VK_ERROR_DEVICE_LOST;

    const GraphicsConfig cfg = dd->config_watcher.Poll();
    if (!cfg.fsr_enabled || !has_info || info.width < 64 || info.height < 64) {
        return dd->QueueSignalReleaseImageANDROID(queue, waitSemaphoreCount, pWaitSemaphores, image, pNativeFenceFd);
    }

    if (!EnsureHalRcasRuntime(dd, info.width, info.height, queue_family)) {
        return dd->QueueSignalReleaseImageANDROID(queue, waitSemaphoreCount, pWaitSemaphores, image, pNativeFenceFd);
    }

    HalRcasRuntime& rt = dd->hal_rcas;
    FrameSlot& slot = rt.slots[(rt.slot_cursor++) % HalRcasRuntime::kNumSlots];
    if (slot.submitted) {
        dd->WaitForFences(dd->device, 1, &slot.fence, VK_TRUE, 250'000'000ULL);
        slot.submitted = false;
    }
    dd->ResetFences(dd->device, 1, &slot.fence);
    dd->ResetCommandBuffer(slot.cmd, 0);

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    if (dd->BeginCommandBuffer(slot.cmd, &bi) != VK_SUCCESS) {
        return dd->QueueSignalReleaseImageANDROID(queue, waitSemaphoreCount, pWaitSemaphores, image, pNativeFenceFd);
    }

    const uint64_t t0 = LiveConfigWatcher::NowNs();
    BarrierImage(dd, slot.cmd, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    BarrierImage(dd, slot.cmd, rt.in_img.image, rt.in_img.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    BlitFull(dd, slot.cmd, image, rt.in_img.image, info.width, info.height);
    BarrierImage(dd, slot.cmd, rt.in_img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    BarrierImage(dd, slot.cmd, rt.out_img.image, rt.out_img.layout, VK_IMAGE_LAYOUT_GENERAL);
    rt.in_img.layout = VK_IMAGE_LAYOUT_GENERAL;
    rt.out_img.layout = VK_IMAGE_LAYOUT_GENERAL;

    rt.rcas.Record(slot.cmd, rt.slot_cursor, rt.in_img.view, rt.out_img.view,
                   info.width, info.height, cfg.fsr_sharpness, static_cast<uint32_t>(cfg.fsr_mode));

    BarrierImage(dd, slot.cmd, rt.out_img.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    rt.out_img.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    BarrierImage(dd, slot.cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    BlitFull(dd, slot.cmd, rt.out_img.image, image, info.width, info.height);
    BarrierImage(dd, slot.cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    dd->EndCommandBuffer(slot.cmd);

    std::vector<VkPipelineStageFlags> stages(waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.waitSemaphoreCount = waitSemaphoreCount;
    sub.pWaitSemaphores = pWaitSemaphores;
    sub.pWaitDstStageMask = stages.empty() ? nullptr : stages.data();
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &slot.cmd;
    sub.signalSemaphoreCount = 1;
    sub.pSignalSemaphores = &slot.chain_sem;

    if (dd->QueueSubmit(queue, 1, &sub, slot.fence) != VK_SUCCESS) {
        return dd->QueueSignalReleaseImageANDROID(queue, waitSemaphoreCount, pWaitSemaphores, image, pNativeFenceFd);
    }
    slot.submitted = true;

    rt.telemetry.real_frames++;
    rt.telemetry.rcas_frames++;
    rt.telemetry.last_rcas_ms = (LiveConfigWatcher::NowNs() - t0) / 1e6;
    const uint64_t now_ms = LiveConfigWatcher::NowMs();
    if (now_ms - rt.last_telemetry_ms >= 1000) {
        rt.last_telemetry_ms = now_ms;
        WriteTelemetry(rt.telemetry, info.width, info.height, cfg);
    }

    return dd->QueueSignalReleaseImageANDROID(queue, 1, &slot.chain_sem, image, pNativeFenceFd);
}

VKAPI_ATTR VkResult VKAPI_CALL HookCreateSwapchainKHR(VkDevice device,
                                                      const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                      const VkAllocationCallbacks* pAllocator,
                                                      VkSwapchainKHR* pSwapchain) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd || !dd->CreateSwapchainKHR) return VK_ERROR_INITIALIZATION_FAILED;

    VkSwapchainCreateInfoKHR mod_ci = *pCreateInfo;
    VkSurfaceCapabilitiesKHR caps{};
    bool has_caps = dd->inst && dd->inst->GetPhysicalDeviceSurfaceCapabilitiesKHR &&
                    dd->inst->GetPhysicalDeviceSurfaceCapabilitiesKHR(dd->physical_device, pCreateInfo->surface, &caps) == VK_SUCCESS;
    if (has_caps) {
        VkImageUsageFlags want = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        mod_ci.imageUsage |= (want & caps.supportedUsageFlags);
        uint32_t desired_imgs = std::max(mod_ci.minImageCount, mod_ci.minImageCount + 2);
        if (caps.maxImageCount > 0) desired_imgs = std::min(desired_imgs, caps.maxImageCount);
        mod_ci.minImageCount = desired_imgs;
    } else {
        mod_ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }

    VkResult res = dd->CreateSwapchainKHR(device, &mod_ci, pAllocator, pSwapchain);
    if (res != VK_SUCCESS) res = dd->CreateSwapchainKHR(device, pCreateInfo, pAllocator, pSwapchain);
    if (res != VK_SUCCESS) return res;

    auto rt = std::make_unique<SwapchainRuntime>();
    rt->swapchain = *pSwapchain;
    rt->format = mod_ci.imageFormat;
    rt->extent = mod_ci.imageExtent;

    uint32_t count = 0;
    if (dd->GetSwapchainImagesKHR && dd->GetSwapchainImagesKHR(device, *pSwapchain, &count, nullptr) == VK_SUCCESS && count > 0) {
        rt->swap_images.resize(count);
        dd->GetSwapchainImagesKHR(device, *pSwapchain, &count, rt->swap_images.data());
    }

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd->swapchains[*pSwapchain] = std::move(rt);
    }
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL HookDestroySwapchainKHR(VkDevice device,
                                                   VkSwapchainKHR swapchain,
                                                   const VkAllocationCallbacks* pAllocator) {
    DeviceDispatch* dd = nullptr;
    std::unique_ptr<SwapchainRuntime> owned;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
        if (dd) {
            auto it = dd->swapchains.find(swapchain);
            if (it != dd->swapchains.end()) {
                owned = std::move(it->second);
                dd->swapchains.erase(it);
            }
        }
    }
    if (dd && owned) DestroySwapchainRuntime(dd, owned.get());
    if (dd && dd->DestroySwapchainKHR) dd->DestroySwapchainKHR(device, swapchain, pAllocator);
}

VKAPI_ATTR VkResult VKAPI_CALL HookGetSwapchainImagesKHR(VkDevice device,
                                                         VkSwapchainKHR swapchain,
                                                         uint32_t* pSwapchainImageCount,
                                                         VkImage* pSwapchainImages) {
    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd || !dd->GetSwapchainImagesKHR) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = dd->GetSwapchainImagesKHR(device, swapchain, pSwapchainImageCount, pSwapchainImages);
    if ((res == VK_SUCCESS || res == VK_INCOMPLETE) && pSwapchainImages && pSwapchainImageCount && *pSwapchainImageCount > 0) {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = dd->swapchains.find(swapchain);
        if (it != dd->swapchains.end()) {
            it->second->swap_images.assign(pSwapchainImages, pSwapchainImages + *pSwapchainImageCount);
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL HookQueuePresentKHR(VkQueue queue, const VkPresentInfoKHR* pPresentInfo) {
    DeviceDispatch* dd = nullptr;
    uint32_t queue_family = 0;
    SwapchainRuntime* rt = nullptr;

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDeviceForQueue(queue);
        if (dd) {
            auto qit = dd->queue_families.find(queue);
            if (qit != dd->queue_families.end()) queue_family = qit->second;
            if (pPresentInfo && pPresentInfo->swapchainCount == 1) {
                auto sit = dd->swapchains.find(pPresentInfo->pSwapchains[0]);
                if (sit != dd->swapchains.end()) rt = sit->second.get();
            }
        }
    }

    if (!dd || !dd->QueuePresentKHR) return VK_ERROR_DEVICE_LOST;
    if (!pPresentInfo || !rt) return dd->QueuePresentKHR(queue, pPresentInfo);

    const GraphicsConfig cfg = dd->config_watcher.Poll();
    if (!cfg.zerofg_enabled && !cfg.fsr_enabled) {
        rt->has_prev = false;
        return dd->QueuePresentKHR(queue, pPresentInfo);
    }

    const uint32_t real_idx = pPresentInfo->pImageIndices[0];
    if (real_idx >= rt->swap_images.size()) return dd->QueuePresentKHR(queue, pPresentInfo);

    if (!EnsureSwapchainRuntime(dd, rt, queue_family, cfg)) return dd->QueuePresentKHR(queue, pPresentInfo);

    const uint32_t w = rt->extent.width;
    const uint32_t h = rt->extent.height;
    VkImage swap_img = rt->swap_images[real_idx];
    WorkingImage& curr = rt->history[rt->curr_hist_idx];
    WorkingImage& prev = rt->history[1 - rt->curr_hist_idx];

    FrameSlot& cap = AcquireSlot(dd, rt);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    if (dd->BeginCommandBuffer(cap.cmd, &bi) != VK_SUCCESS) return dd->QueuePresentKHR(queue, pPresentInfo);

    const uint64_t t_rcas_start = LiveConfigWatcher::NowNs();

    BarrierImage(dd, cap.cmd, swap_img, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    BarrierImage(dd, cap.cmd, curr.image, curr.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    BlitFull(dd, cap.cmd, swap_img, curr.image, w, h);
    curr.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

    if (cfg.fsr_enabled && rt->rcas.IsReady()) {
        BarrierImage(dd, cap.cmd, curr.image, curr.layout, VK_IMAGE_LAYOUT_GENERAL);
        BarrierImage(dd, cap.cmd, rt->rcas_out.image, rt->rcas_out.layout, VK_IMAGE_LAYOUT_GENERAL);
        curr.layout = VK_IMAGE_LAYOUT_GENERAL;
        rt->rcas_out.layout = VK_IMAGE_LAYOUT_GENERAL;

        rt->rcas.Record(cap.cmd, rt->slot_cursor, curr.view, rt->rcas_out.view, w, h,
                        cfg.fsr_sharpness, static_cast<uint32_t>(cfg.fsr_mode));

        BarrierImage(dd, cap.cmd, rt->rcas_out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        BarrierImage(dd, cap.cmd, swap_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        BlitFull(dd, cap.cmd, rt->rcas_out.image, swap_img, w, h);
        BarrierImage(dd, cap.cmd, swap_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

        BarrierImage(dd, cap.cmd, curr.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        BlitFull(dd, cap.cmd, rt->rcas_out.image, curr.image, w, h);
        rt->rcas_out.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        curr.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        rt->telemetry.rcas_frames++;
    } else {
        BarrierImage(dd, cap.cmd, swap_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }

    BarrierImage(dd, cap.cmd, curr.image, curr.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    curr.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    dd->EndCommandBuffer(cap.cmd);

    std::vector<VkPipelineStageFlags> wait_stages(pPresentInfo->waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo cap_sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    cap_sub.waitSemaphoreCount = pPresentInfo->waitSemaphoreCount;
    cap_sub.pWaitSemaphores = pPresentInfo->pWaitSemaphores;
    cap_sub.pWaitDstStageMask = wait_stages.empty() ? nullptr : wait_stages.data();
    cap_sub.commandBufferCount = 1;
    cap_sub.pCommandBuffers = &cap.cmd;
    cap_sub.signalSemaphoreCount = 1;
    cap_sub.pSignalSemaphores = &cap.chain_sem;

    if (dd->QueueSubmit(queue, 1, &cap_sub, cap.fence) != VK_SUCCESS) return dd->QueuePresentKHR(queue, pPresentInfo);
    cap.submitted = true;
    VkSemaphore cur_sem = cap.chain_sem;

    if (cfg.fsr_enabled) rt->telemetry.last_rcas_ms = (LiveConfigWatcher::NowNs() - t_rcas_start) / 1e6;

    const uint64_t now_ns = LiveConfigWatcher::NowNs();
    if (rt->last_real_present_ns > 0 && now_ns > rt->last_real_present_ns) {
        double dt = static_cast<double>(now_ns - rt->last_real_present_ns);
        if (dt > 4e6 && dt < 200e6) rt->smoothed_frame_ns = rt->smoothed_frame_ns * 0.8 + dt * 0.2;
    }
    rt->last_real_present_ns = now_ns;

    const uint64_t curr_seq = ++rt->frame_seq;
    if (cfg.zerofg_enabled && rt->zerofg && rt->has_prev && dd->AcquireNextImageKHR) {
        std::array<float, 3> phases{};
        uint32_t phase_count = 0;
        if (cfg.zerofg_multiplier == 2) { phases[0] = 0.5f; phase_count = 1; }
        else if (cfg.zerofg_multiplier == 3) { phases[0] = 1.0f / 3.0f; phases[1] = 2.0f / 3.0f; phase_count = 2; }
        else { phases[0] = 0.25f; phases[1] = 0.50f; phases[2] = 0.75f; phase_count = 3; }

        const uint64_t t_zfg_start = LiveConfigWatcher::NowNs();
        for (uint32_t p = 0; p < phase_count; ++p) {
            FrameSlot& gen = AcquireSlot(dd, rt);
            uint32_t gen_idx = 0;
            VkResult acq = dd->AcquireNextImageKHR(dd->device, rt->swapchain, 4'000'000ULL,
                                                   gen.acquire_sem, VK_NULL_HANDLE, &gen_idx);
            if ((acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) || gen_idx >= rt->swap_images.size()) break;
            if (dd->BeginCommandBuffer(gen.cmd, &bi) != VK_SUCCESS) break;

            BarrierImage(dd, gen.cmd, rt->gen_out.image, rt->gen_out.layout, VK_IMAGE_LAYOUT_GENERAL);
            rt->gen_out.layout = VK_IMAGE_LAYOUT_GENERAL;

            zerofg::Image z_prev{prev.image, prev.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_R8G8B8A8_UNORM, w, h,
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            z_prev.sequence = curr_seq - 1;
            zerofg::Image z_curr{curr.image, curr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_R8G8B8A8_UNORM, w, h,
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            z_curr.sequence = curr_seq;
            zerofg::Image z_out{rt->gen_out.image, rt->gen_out.view, VK_IMAGE_LAYOUT_GENERAL, VK_FORMAT_R8G8B8A8_UNORM, w, h,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};

            uint32_t z_ctx = (rt->zerofg_ctx_cursor++) % SwapchainRuntime::kZeroFgContexts;
            zerofg::Status zst = rt->zerofg->Interpolate(gen.cmd, z_ctx, z_prev, z_curr, phases[p], z_out);
            if (zst != zerofg::Status::kSuccess) {
                dd->EndCommandBuffer(gen.cmd);
                break;
            }

            VkImage gen_swap_img = rt->swap_images[gen_idx];
            BarrierImage(dd, gen.cmd, rt->gen_out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            rt->gen_out.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            BarrierImage(dd, gen.cmd, gen_swap_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            BlitFull(dd, gen.cmd, rt->gen_out.image, gen_swap_img, w, h);
            BarrierImage(dd, gen.cmd, gen_swap_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
            dd->EndCommandBuffer(gen.cmd);

            VkSemaphore waits[2] = {cur_sem, gen.acquire_sem};
            VkPipelineStageFlags stages[2] = {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
            VkSemaphore signals[2] = {gen.present_sem, gen.chain_sem};

            VkSubmitInfo g_sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            g_sub.waitSemaphoreCount = 2;
            g_sub.pWaitSemaphores = waits;
            g_sub.pWaitDstStageMask = stages;
            g_sub.commandBufferCount = 1;
            g_sub.pCommandBuffers = &gen.cmd;
            g_sub.signalSemaphoreCount = 2;
            g_sub.pSignalSemaphores = signals;

            if (dd->QueueSubmit(queue, 1, &g_sub, gen.fence) != VK_SUCCESS) break;
            gen.submitted = true;
            cur_sem = gen.chain_sem;

            VkPresentInfoKHR gen_pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            gen_pi.waitSemaphoreCount = 1;
            gen_pi.pWaitSemaphores = &gen.present_sem;
            gen_pi.swapchainCount = 1;
            gen_pi.pSwapchains = &rt->swapchain;
            gen_pi.pImageIndices = &gen_idx;

            VkResult gp = dd->QueuePresentKHR(queue, &gen_pi);
            if (gp == VK_SUCCESS || gp == VK_SUBOPTIMAL_KHR) rt->telemetry.generated_frames++;

            if (cfg.zerofg_pacing && phase_count > 0) {
                double slice_ms = (rt->smoothed_frame_ns / 1e6) / static_cast<double>(phase_count + 1);
                double sleep_ms = std::clamp(slice_ms * 0.55, 1.0, 10.0);
                std::this_thread::sleep_for(std::chrono::microseconds(static_cast<int64_t>(sleep_ms * 1000.0)));
            }
        }
        rt->telemetry.last_zerofg_ms = (LiveConfigWatcher::NowNs() - t_zfg_start) / 1e6;
    }

    VkPresentInfoKHR real_pi = *pPresentInfo;
    real_pi.waitSemaphoreCount = 1;
    real_pi.pWaitSemaphores = &cur_sem;
    VkResult pres = dd->QueuePresentKHR(queue, &real_pi);

    rt->telemetry.real_frames++;
    rt->curr_hist_idx = 1 - rt->curr_hist_idx;
    rt->has_prev = true;

    const uint64_t now_ms = LiveConfigWatcher::NowMs();
    if (now_ms - rt->last_telemetry_ms >= 1000) {
        rt->last_telemetry_ms = now_ms;
        WriteTelemetry(rt->telemetry, w, h, cfg);
    }

    return pres;
}

} // namespace

void SetHalBaseProcs(PFN_vkCreateInstance base_create_instance, PFN_vkGetInstanceProcAddr base_gipa) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_hal_base_create_instance = base_create_instance;
    g_hal_base_gipa = base_gipa;
}

VKAPI_ATTR VkResult VKAPI_CALL HalCreateInstance(const VkInstanceCreateInfo* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator,
                                                 VkInstance* pInstance) {
    return CreateInstanceInternal(pCreateInfo, pAllocator, pInstance, true);
}

PFN_vkVoidFunction GetDeviceProcAddrCore(VkDevice device, const char* pName) {
    if (!pName) return nullptr;
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(GetDeviceProcAddrCore);

    DeviceDispatch* dd = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        dd = FindDevice(device);
    }
    if (!dd) return nullptr;

    const bool is_hal = (dd->inst && dd->inst->is_hal);

    if (std::strcmp(pName, "vkDestroyDevice") == 0)
        return dd->DestroyDevice ? reinterpret_cast<PFN_vkVoidFunction>(HookDestroyDevice) : nullptr;
    if (std::strcmp(pName, "vkGetDeviceQueue") == 0)
        return dd->GetDeviceQueue ? reinterpret_cast<PFN_vkVoidFunction>(HookGetDeviceQueue) : nullptr;
    if (std::strcmp(pName, "vkGetDeviceQueue2") == 0)
        return dd->GetDeviceQueue2 ? reinterpret_cast<PFN_vkVoidFunction>(HookGetDeviceQueue2) : nullptr;

    if (is_hal) {
        // Android HAL mode: libvulkan.so implements VK_KHR_swapchain on top of VK_ANDROID_native_buffer.
        // Only hook HAL image/present entry points that the underlying Adreno driver provides.
        if (std::strcmp(pName, "vkCreateImage") == 0)
            return dd->CreateImage ? reinterpret_cast<PFN_vkVoidFunction>(HookCreateImage) : nullptr;
        if (std::strcmp(pName, "vkDestroyImage") == 0)
            return dd->DestroyImage ? reinterpret_cast<PFN_vkVoidFunction>(HookDestroyImage) : nullptr;
        if (std::strcmp(pName, "vkQueueSignalReleaseImageANDROID") == 0)
            return dd->QueueSignalReleaseImageANDROID
                ? reinterpret_cast<PFN_vkVoidFunction>(HookQueueSignalReleaseImageANDROID)
                : nullptr;
    } else {
        // Vulkan Layer mode: sits above VK_KHR_swapchain -> supports ZeroFG v1.3 + FSR1 RCAS.
        if (std::strcmp(pName, "vkCreateSwapchainKHR") == 0)
            return dd->CreateSwapchainKHR ? reinterpret_cast<PFN_vkVoidFunction>(HookCreateSwapchainKHR) : nullptr;
        if (std::strcmp(pName, "vkDestroySwapchainKHR") == 0)
            return dd->DestroySwapchainKHR ? reinterpret_cast<PFN_vkVoidFunction>(HookDestroySwapchainKHR) : nullptr;
        if (std::strcmp(pName, "vkGetSwapchainImagesKHR") == 0)
            return dd->GetSwapchainImagesKHR ? reinterpret_cast<PFN_vkVoidFunction>(HookGetSwapchainImagesKHR) : nullptr;
        if (std::strcmp(pName, "vkQueuePresentKHR") == 0)
            return dd->QueuePresentKHR ? reinterpret_cast<PFN_vkVoidFunction>(HookQueuePresentKHR) : nullptr;
    }

    if (dd->GetDeviceProcAddr) return dd->GetDeviceProcAddr(device, pName);
    return nullptr;
}

PFN_vkVoidFunction GetInstanceProcAddrCore(VkInstance instance,
                                           const char* pName,
                                           PFN_vkGetInstanceProcAddr next_gipa,
                                           bool is_hal_wrapper) {
    if (!pName) return nullptr;
    if (std::strcmp(pName, "vkCreateInstance") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(is_hal_wrapper ? HalCreateInstance : HookCreateInstance);
    if (std::strcmp(pName, "vkDestroyInstance") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(HookDestroyInstance);
    if (std::strcmp(pName, "vkEnumeratePhysicalDevices") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(HookEnumeratePhysicalDevices);
    if (std::strcmp(pName, "vkEnumeratePhysicalDeviceGroups") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(HookEnumeratePhysicalDeviceGroups);
    if (std::strcmp(pName, "vkEnumerateDeviceExtensionProperties") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(HookEnumerateDeviceExtensionProperties);
    if (std::strcmp(pName, "vkCreateDevice") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(HookCreateDevice);
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0)
        return reinterpret_cast<PFN_vkVoidFunction>(GetDeviceProcAddrCore);

    if (instance != VK_NULL_HANDLE) {
        InstanceDispatch* id = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            id = FindInstance(instance);
        }
        PFN_vkVoidFunction base_fn = (id && id->GetInstanceProcAddr) ? id->GetInstanceProcAddr(instance, pName) : nullptr;

        if (!is_hal_wrapper) {
            if (std::strcmp(pName, "vkCreateSwapchainKHR") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookCreateSwapchainKHR);
            if (std::strcmp(pName, "vkDestroySwapchainKHR") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookDestroySwapchainKHR);
            if (std::strcmp(pName, "vkGetSwapchainImagesKHR") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookGetSwapchainImagesKHR);
            if (std::strcmp(pName, "vkQueuePresentKHR") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookQueuePresentKHR);
        } else if (base_fn != nullptr) {
            if (std::strcmp(pName, "vkDestroyDevice") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookDestroyDevice);
            if (std::strcmp(pName, "vkGetDeviceQueue") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookGetDeviceQueue);
            if (std::strcmp(pName, "vkGetDeviceQueue2") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookGetDeviceQueue2);
            if (std::strcmp(pName, "vkCreateImage") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookCreateImage);
            if (std::strcmp(pName, "vkDestroyImage") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookDestroyImage);
            if (std::strcmp(pName, "vkQueueSignalReleaseImageANDROID") == 0)
                return reinterpret_cast<PFN_vkVoidFunction>(HookQueueSignalReleaseImageANDROID);
        }

        if (base_fn) return base_fn;
    }

    if (next_gipa) return next_gipa(instance, pName);
    if (is_hal_wrapper && g_hal_base_gipa) return g_hal_base_gipa(instance, pName);
    return nullptr;
}

} // namespace odinhub

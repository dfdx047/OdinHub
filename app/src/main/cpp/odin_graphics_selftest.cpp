// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#define VK_USE_PLATFORM_ANDROID_KHR
#include "odin_gfx_config.h"
#include "odin_rcas_pass.h"
#include "zerofg/zerofg.h"
#include <vulkan/vulkan_android.h>

#include <android/log.h>
#include <android/native_window_jni.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>

#define ST_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "OdinHubSelfTest", __VA_ARGS__)
#define ST_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "OdinHubSelfTest", __VA_ARGS__)

namespace odinhub {

namespace {

bool FileExists(const char* p) {
    struct stat st{};
    return p && stat(p, &st) == 0;
}

std::string ReadSmallFile(const char* p) {
    std::ifstream f(p);
    if (!f) return "";
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == '\0' || s.back() == ' ')) {
        s.pop_back();
    }
    return s;
}

struct TestImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
};

struct TestBuffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
};

uint32_t FindMem(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & props) == props)) return i;
    }
    return UINT32_MAX;
}

bool CreateTestImage(VkPhysicalDevice phys, VkDevice dev, uint32_t w, uint32_t h, TestImage& out) {
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateImage(dev, &ici, nullptr, &out.image) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(dev, out.image, &mr);
    uint32_t idx = FindMem(phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (idx == UINT32_MAX) return false;
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, idx};
    if (vkAllocateMemory(dev, &mai, nullptr, &out.mem) != VK_SUCCESS) return false;
    if (vkBindImageMemory(dev, out.image, out.mem, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = out.image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return vkCreateImageView(dev, &ivci, nullptr, &out.view) == VK_SUCCESS;
}

bool CreateTestBuffer(VkPhysicalDevice phys, VkDevice dev, VkDeviceSize size, VkBufferUsageFlags usage, TestBuffer& out) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(dev, &bci, nullptr, &out.buf) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkGetBufferMemoryRequirements(dev, out.buf, &mr);
    uint32_t idx = FindMem(phys, mr.memoryTypeBits,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (idx == UINT32_MAX) return false;
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, idx};
    if (vkAllocateMemory(dev, &mai, nullptr, &out.mem) != VK_SUCCESS) return false;
    return vkBindBufferMemory(dev, out.buf, out.mem, 0) == VK_SUCCESS;
}

void Barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout oldL, VkImageLayout newL) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = oldL;
    b.newLayout = newL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &b);
}

void FillSceneFrame(std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, int box_x, int box_y, int box_size) {
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            // Subtle dark gradient background so optical flow has clean contrast
            uint8_t bg = static_cast<uint8_t>(20 + ((x + y) % 16));
            uint8_t r = bg, g = bg, b = static_cast<uint8_t>(bg + 10);
            if (static_cast<int>(x) >= box_x && static_cast<int>(x) < box_x + box_size &&
                static_cast<int>(y) >= box_y && static_cast<int>(y) < box_y + box_size) {
                // High-contrast textured bright sprite
                bool checker = (((x - box_x) / 8) + ((y - box_y) / 8)) % 2 == 0;
                r = checker ? 245 : 200;
                g = checker ? 235 : 170;
                b = checker ? 220 : 120;
            }
            rgba[idx + 0] = r;
            rgba[idx + 1] = g;
            rgba[idx + 2] = b;
            rgba[idx + 3] = 255;
        }
    }
}

void FillSoftEdgeFrame(std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            // Realistic blurred step edge (box-filtered transition) at x = w/2
            int dx = static_cast<int>(x) - static_cast<int>(w / 2);
            uint8_t v = 200;
            if (dx <= -2) v = 60;
            else if (dx == -1) v = 95;
            else if (dx == 0) v = 165;
            else v = 200;
            rgba[idx + 0] = v;
            rgba[idx + 1] = v;
            rgba[idx + 2] = v;
            rgba[idx + 3] = 255;
        }
    }
}

} // namespace

// Real hardware probe of Qualcomm Hexagon CDSP / NPU availability on this device.
std::string ProbeNpuHardware(const std::string& app_files_dir) {
    std::string dt_status = ReadSmallFile("/sys/firmware/devicetree/base/soc/remoteproc-cdsp@32300000/status");
    bool has_cdsp_dev = FileExists("/dev/fastrpc-cdsp") || FileExists("/dev/fastrpc-cdsp-secure");
    bool has_cdsp_rpc = FileExists("/vendor/lib64/libcdsprpc.so");
    bool has_htp_skel = FileExists("/vendor/etc/ASR_binary/Whisper/libQnnHtpV79Skel.so") ||
                        FileExists("/vendor/dsp/cdsp/libQnnHtpV79Skel.so") ||
                        FileExists("/vendor/dsp/cdsp/libQnnHtpV73Skel.so");
    bool has_user_qnn = !app_files_dir.empty() && FileExists((app_files_dir + "/npu/libQnnHtp.so").c_str());
    bool has_user_fsr4_ctx = !app_files_dir.empty() && FileExists((app_files_dir + "/npu/bin_cfnhwc.bin").c_str());

    bool cdsp_remoteproc_running = false;
    if (DIR* d = opendir("/sys/class/remoteproc")) {
        while (auto* ent = readdir(d)) {
            if (std::strncmp(ent->d_name, "remoteproc", 10) != 0) continue;
            std::string base = std::string("/sys/class/remoteproc/") + ent->d_name;
            std::string name = ReadSmallFile((base + "/name").c_str());
            if (name.find("cdsp") != std::string::npos || name.find("hexagon") != std::string::npos) {
                std::string st = ReadSmallFile((base + "/state").c_str());
                if (st.find("running") != std::string::npos || st.empty()) {
                    cdsp_remoteproc_running = true;
                }
            }
        }
        closedir(d);
    }

    const bool dt_locked = (dt_status == "no" || dt_status == "disabled");
    const bool npu_ready = has_cdsp_dev && cdsp_remoteproc_running && !dt_locked;
    const bool fsr4_npu_ready = npu_ready && has_user_qnn && has_user_fsr4_ctx;

    std::ostringstream os;
    os << "dt_cdsp_status=" << (dt_status.empty() ? "unknown" : dt_status) << "\n"
       << "cdsp_remoteproc_running=" << (cdsp_remoteproc_running ? 1 : 0) << "\n"
       << "fastrpc_cdsp_node=" << (has_cdsp_dev ? 1 : 0) << "\n"
       << "libcdsprpc=" << (has_cdsp_rpc ? 1 : 0) << "\n"
       << "vendor_htp_skel=" << (has_htp_skel ? 1 : 0) << "\n"
       << "user_qnn_runtime=" << (has_user_qnn ? 1 : 0) << "\n"
       << "user_fsr4_context=" << (has_user_fsr4_ctx ? 1 : 0) << "\n"
       << "npu_unlocked=" << (npu_ready ? 1 : 0) << "\n"
       << "fsr4_npu_ready=" << (fsr4_npu_ready ? 1 : 0) << "\n"
       << "active_upscaler_backend=" << (fsr4_npu_ready ? "Hexagon-HTP-FSR4" : "Adreno-Vulkan-FSR1-RCAS") << "\n";
    return os.str();
}

// Executes a real on-GPU Vulkan 1.3 functional test of ZeroFG v1.3 + FSR1 RCAS on the device's GPU.
std::string RunRealGraphicsSelfTest() {
    std::ostringstream out;

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "OdinHubSelfTest";
    app.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;

    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) {
        return "status=FAIL\nerror=vkCreateInstance failed\n";
    }

    uint32_t phys_count = 0;
    vkEnumeratePhysicalDevices(inst, &phys_count, nullptr);
    if (phys_count == 0) {
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=no Vulkan physical devices\n";
    }
    std::vector<VkPhysicalDevice> phys_list(phys_count);
    vkEnumeratePhysicalDevices(inst, &phys_count, phys_list.data());
    VkPhysicalDevice phys = phys_list[0];

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(phys, &props);
    VkPhysicalDeviceFeatures avail_feats{};
    vkGetPhysicalDeviceFeatures(phys, &avail_feats);

    VkPhysicalDeviceVulkan13Features f13{};
    f13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    VkPhysicalDeviceVulkan12Features f12{};
    f12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    f12.pNext = &f13;
    VkPhysicalDeviceFeatures2 f2{};
    f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    f2.pNext = &f12;
    vkGetPhysicalDeviceFeatures2(phys, &f2);

    VkPhysicalDeviceSubgroupProperties sg_props{};
    sg_props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
    VkPhysicalDeviceProperties2 p2{};
    p2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    p2.pNext = &sg_props;
    vkGetPhysicalDeviceProperties2(phys, &p2);

    uint32_t qf_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qf_count, nullptr);
    std::vector<VkQueueFamilyProperties> qfs(qf_count);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qf_count, qfs.data());
    uint32_t qf = 0;
    for (uint32_t i = 0; i < qf_count; ++i) {
        if ((qfs[i].queueFlags & (VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT)) ==
            (VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT)) {
            qf = i;
            break;
        }
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, qf, 1, &prio};

    VkPhysicalDeviceVulkan13Features en13{};
    en13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    en13.synchronization2 = f13.synchronization2;
    VkPhysicalDeviceVulkan12Features en12{};
    en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    en12.shaderFloat16 = f12.shaderFloat16;
    en12.pNext = &en13;

    VkPhysicalDeviceFeatures en_feats{};
    en_feats.shaderStorageImageExtendedFormats = avail_feats.shaderStorageImageExtendedFormats;

    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = &en12;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.pEnabledFeatures = &en_feats;

    VkDevice dev = VK_NULL_HANDLE;
    if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) {
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=vkCreateDevice failed\n";
    }
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(dev, qf, 0, &queue);

    constexpr uint32_t W = 640;
    constexpr uint32_t H = 360;
    const VkDeviceSize img_bytes = static_cast<VkDeviceSize>(W) * H * 4;

    TestImage imgA{}, imgB{}, imgGen{}, imgRcasIn{}, imgRcasOut{};
    TestBuffer bufA{}, bufB{}, bufOut{}, bufRcasIn{}, bufRcasOut{};
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;

    bool alloc_ok =
        CreateTestImage(phys, dev, W, H, imgA) &&
        CreateTestImage(phys, dev, W, H, imgB) &&
        CreateTestImage(phys, dev, W, H, imgGen) &&
        CreateTestImage(phys, dev, W, H, imgRcasIn) &&
        CreateTestImage(phys, dev, W, H, imgRcasOut) &&
        CreateTestBuffer(phys, dev, img_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, bufA) &&
        CreateTestBuffer(phys, dev, img_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, bufB) &&
        CreateTestBuffer(phys, dev, img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, bufOut) &&
        CreateTestBuffer(phys, dev, img_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, bufRcasIn) &&
        CreateTestBuffer(phys, dev, img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, bufRcasOut);

    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qf};
    alloc_ok = alloc_ok && (vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS);
    if (alloc_ok) {
        VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                         pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        alloc_ok = (vkAllocateCommandBuffers(dev, &cbai, &cmd) == VK_SUCCESS);
    }

    if (!alloc_ok) {
        vkDeviceWaitIdle(dev);
        vkDestroyDevice(dev, nullptr);
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=resource allocation failed\n";
    }

    // Prepare Frame A (box at x=160) and Frame B (box at x=224 -> exact midpoint x=192)
    std::vector<uint8_t> pixelsA, pixelsB, pixelsRcas;
    FillSceneFrame(pixelsA, W, H, 160, 120, 96);
    FillSceneFrame(pixelsB, W, H, 224, 120, 96);
    FillSoftEdgeFrame(pixelsRcas, W, H);

    auto uploadBuf = [&](TestBuffer& tb, const std::vector<uint8_t>& src) {
        void* p = nullptr;
        vkMapMemory(dev, tb.mem, 0, img_bytes, 0, &p);
        std::memcpy(p, src.data(), img_bytes);
        vkUnmapMemory(dev, tb.mem);
    };
    uploadBuf(bufA, pixelsA);
    uploadBuf(bufB, pixelsB);
    uploadBuf(bufRcasIn, pixelsRcas);

    // ---- 1) Test ZeroFG v1.3 on Real GPU ----
    zerofg::Capabilities caps{};
    caps.effective_api_version = std::min(props.apiVersion, VK_API_VERSION_1_3);
    caps.synchronization2_enabled = en13.synchronization2 == VK_TRUE;
    caps.shader_storage_image_extended_formats_enabled = en_feats.shaderStorageImageExtendedFormats == VK_TRUE;
    caps.shader_float16_supported = f12.shaderFloat16 == VK_TRUE;
    caps.shader_float16_enabled = en12.shaderFloat16 == VK_TRUE;
    caps.subgroup_size = sg_props.subgroupSize;
    caps.subgroup_supported_stages = sg_props.supportedStages;
    caps.subgroup_supported_operations = sg_props.supportedOperations;

    zerofg::CreateInfo zci{};
    zci.vulkan.instance = inst;
    zci.vulkan.physical_device = phys;
    zci.vulkan.device = dev;
    zci.vulkan.get_instance_proc_addr = vkGetInstanceProcAddr;
    zci.mode = zerofg::Mode::kReallyZero;
    zci.backend = zerofg::Backend::kAuto;
    zci.frame_context_count = 2;
    zci.capabilities = caps;

    zerofg::Status zst = zerofg::Status::kUnsupported;
    auto interp = zerofg::Interpolator::Create(zci, &zst);
    if (!interp) {
        zci.backend = zerofg::Backend::kCompat;
        interp = zerofg::Interpolator::Create(zci, &zst);
    }

    bool zerofg_pass = false;
    double zerofg_ms = 0.0;
    double centroid_x = 0.0;
    if (interp && interp->Resize(W, H, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM) == zerofg::Status::kSuccess) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkBeginCommandBuffer(cmd, &bi);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {W, H, 1};

        Barrier(cmd, imgA.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        Barrier(cmd, imgB.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(cmd, bufA.buf, imgA.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        vkCmdCopyBufferToImage(cmd, bufB.buf, imgB.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        Barrier(cmd, imgA.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Barrier(cmd, imgB.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Barrier(cmd, imgGen.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

        vkEndCommandBuffer(cmd);
        VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);

        zerofg::Image zA{imgA.image, imgA.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_R8G8B8A8_UNORM, W, H,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        zA.sequence = 1;
        zerofg::Image zB{imgB.image, imgB.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_R8G8B8A8_UNORM, W, H,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        zB.sequence = 2;
        zerofg::Image zOut{imgGen.image, imgGen.view, VK_IMAGE_LAYOUT_GENERAL, VK_FORMAT_R8G8B8A8_UNORM, W, H,
                           VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};

        // Warm-up run + timed steady-state ZeroFG GPU execution
        zerofg::Status ist = zerofg::Status::kVulkanError;
        for (int iter = 0; iter < 2; ++iter) {
            vkResetCommandBuffer(cmd, 0);
            vkBeginCommandBuffer(cmd, &bi);
            uint64_t t0 = LiveConfigWatcher::NowNs();
            ist = interp->Interpolate(cmd, static_cast<uint32_t>(iter % 2), zA, zB, 0.5f, zOut);
            vkEndCommandBuffer(cmd);
            if (ist != zerofg::Status::kSuccess) break;
            vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
            vkQueueWaitIdle(queue);
            zerofg_ms = (LiveConfigWatcher::NowNs() - t0) / 1e6;
        }
        if (ist == zerofg::Status::kSuccess) {

            // Readback generated frame
            vkResetCommandBuffer(cmd, 0);
            vkBeginCommandBuffer(cmd, &bi);
            Barrier(cmd, imgGen.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            vkCmdCopyImageToBuffer(cmd, imgGen.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bufOut.buf, 1, &copy);
            vkEndCommandBuffer(cmd);
            vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
            vkQueueWaitIdle(queue);

            void* p = nullptr;
            vkMapMemory(dev, bufOut.mem, 0, img_bytes, 0, &p);
            const auto* gen = reinterpret_cast<const uint8_t*>(p);

            // Compute weighted centroid of bright sprite (expected center: box [192..288) -> center ~240.0)
            // Frame A center = 160 + 48 = 208.0, Frame B center = 224 + 48 = 272.0, exact midpoint = 240.0
            double sum_w = 0.0, sum_wx = 0.0;
            uint64_t diff_from_a = 0, diff_from_b = 0;
            for (uint32_t y = 100; y < 240; ++y) {
                for (uint32_t x = 120; x < 360; ++x) {
                    size_t idx = (static_cast<size_t>(y) * W + x) * 4;
                    int r = gen[idx];
                    if (r > 120) {
                        double w_px = static_cast<double>(r - 120);
                        sum_w += w_px;
                        sum_wx += w_px * static_cast<double>(x);
                    }
                    diff_from_a += static_cast<uint64_t>(std::abs(static_cast<int>(gen[idx]) - static_cast<int>(pixelsA[idx])));
                    diff_from_b += static_cast<uint64_t>(std::abs(static_cast<int>(gen[idx]) - static_cast<int>(pixelsB[idx])));
                }
            }
            vkUnmapMemory(dev, bufOut.mem);

            if (sum_w > 1000.0) {
                centroid_x = sum_wx / sum_w;
                // Midpoint between 208 and 272 is 240; verify it genuinely moved to the middle!
                zerofg_pass = (centroid_x > 224.0 && centroid_x < 256.0 && diff_from_a > 50000 && diff_from_b > 50000);
            }
        }
    }

    // ---- 2) Test FSR1 RCAS Compute Shader on Real GPU ----
    OdinRcasPass rcas;
    bool rcas_pass = false;
    double rcas_ms = 0.0;
    int edge_before = 0, edge_after = 0;
    if (rcas.Init(dev, vkGetDeviceProcAddr)) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {W, H, 1};

        vkResetCommandBuffer(cmd, 0);
        vkBeginCommandBuffer(cmd, &bi);
        Barrier(cmd, imgRcasIn.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(cmd, bufRcasIn.buf, imgRcasIn.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        Barrier(cmd, imgRcasIn.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
        Barrier(cmd, imgRcasOut.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        vkEndCommandBuffer(cmd);
        VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);

        vkResetCommandBuffer(cmd, 0);
        vkBeginCommandBuffer(cmd, &bi);
        uint64_t t0 = LiveConfigWatcher::NowNs();
        rcas.Record(cmd, 0, imgRcasIn.view, imgRcasOut.view, W, H, 0.85f, 1u);
        vkEndCommandBuffer(cmd);
        vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);
        rcas_ms = (LiveConfigWatcher::NowNs() - t0) / 1e6;

        vkResetCommandBuffer(cmd, 0);
        vkBeginCommandBuffer(cmd, &bi);
        Barrier(cmd, imgRcasOut.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vkCmdCopyImageToBuffer(cmd, imgRcasOut.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bufRcasOut.buf, 1, &copy);
        vkEndCommandBuffer(cmd);
        vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);

        void* p = nullptr;
        vkMapMemory(dev, bufRcasOut.mem, 0, img_bytes, 0, &p);
        const auto* sharp = reinterpret_cast<const uint8_t*>(p);
        uint32_t midY = H / 2;
        uint32_t xL = W / 2 - 1;
        uint32_t xR = W / 2;
        edge_before = static_cast<int>(pixelsRcas[(midY * W + xR) * 4]) - static_cast<int>(pixelsRcas[(midY * W + xL) * 4]);
        edge_after = static_cast<int>(sharp[(midY * W + xR) * 4]) - static_cast<int>(sharp[(midY * W + xL) * 4]);
        vkUnmapMemory(dev, bufRcasOut.mem);
        rcas_pass = (edge_after > edge_before);
    }

    // Cleanup
    rcas.Destroy();
    interp.reset();
    auto destroyImg = [&](TestImage& ti) {
        if (ti.view) vkDestroyImageView(dev, ti.view, nullptr);
        if (ti.image) vkDestroyImage(dev, ti.image, nullptr);
        if (ti.mem) vkFreeMemory(dev, ti.mem, nullptr);
    };
    auto destroyBuf = [&](TestBuffer& tb) {
        if (tb.buf) vkDestroyBuffer(dev, tb.buf, nullptr);
        if (tb.mem) vkFreeMemory(dev, tb.mem, nullptr);
    };
    destroyImg(imgA); destroyImg(imgB); destroyImg(imgGen); destroyImg(imgRcasIn); destroyImg(imgRcasOut);
    destroyBuf(bufA); destroyBuf(bufB); destroyBuf(bufOut); destroyBuf(bufRcasIn); destroyBuf(bufRcasOut);
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroyInstance(inst, nullptr);

    out << "status=" << ((zerofg_pass && rcas_pass) ? "PASS" : "FAIL") << "\n"
        << "gpu=" << props.deviceName << "\n"
        << "vk_api=" << VK_API_VERSION_MAJOR(props.apiVersion) << "." << VK_API_VERSION_MINOR(props.apiVersion) << "\n"
        << "zerofg_pass=" << (zerofg_pass ? 1 : 0) << "\n"
        << "zerofg_ms=" << zerofg_ms << "\n"
        << "zerofg_centroid_x=" << centroid_x << " (expected ~240.0 between A=208 and B=272)\n"
        << "rcas_pass=" << (rcas_pass ? 1 : 0) << "\n"
        << "rcas_ms=" << rcas_ms << "\n"
        << "rcas_edge_contrast=" << edge_before << "->" << edge_after << "\n";

    ST_LOGI("SelfTest done: %s", out.str().c_str());
    return out.str();
}

// End-to-end live Vulkan swapchain test: renders animated 30 FPS frames to an Android Surface
// through the system Vulkan loader (so libVkLayer_odinhub.so intercepts vkQueuePresentKHR!).
std::string RunLiveSwapchainTest(ANativeWindow* window, int num_frames) {
    if (!window || num_frames <= 0) return "status=FAIL\nerror=invalid window\n";

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "OdinHubLiveLayerTest";
    app.apiVersion = VK_API_VERSION_1_3;

    // Enumerate available Vulkan layers from Android's loader and enable VK_LAYER_ODIN_graphics if present.
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> avail_layers(layer_count);
    if (layer_count > 0) vkEnumerateInstanceLayerProperties(&layer_count, avail_layers.data());
    bool found_odin_layer = false;
    for (const auto& lp : avail_layers) {
        ST_LOGI("Loader discovered Vulkan layer: %s (%s)", lp.layerName, lp.description);
        if (std::strcmp(lp.layerName, "VK_LAYER_ODIN_graphics") == 0) found_odin_layer = true;
    }

    const char* inst_exts[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME };
    const char* inst_layers[] = { "VK_LAYER_ODIN_graphics" };
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = inst_exts;
    if (found_odin_layer) {
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = inst_layers;
    }

    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) {
        return "status=FAIL\nerror=vkCreateInstance failed\n";
    }

    auto fnCreateAndroidSurface = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
        vkGetInstanceProcAddr(inst, "vkCreateAndroidSurfaceKHR"));
    if (!fnCreateAndroidSurface) {
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=no vkCreateAndroidSurfaceKHR\n";
    }

    VkAndroidSurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, nullptr, 0, window};
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (fnCreateAndroidSurface(inst, &sci, nullptr, &surface) != VK_SUCCESS) {
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=vkCreateAndroidSurfaceKHR failed\n";
    }

    uint32_t phys_count = 0;
    vkEnumeratePhysicalDevices(inst, &phys_count, nullptr);
    if (phys_count == 0) {
        vkDestroySurfaceKHR(inst, surface, nullptr);
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=no physical device\n";
    }
    std::vector<VkPhysicalDevice> phys_list(phys_count);
    vkEnumeratePhysicalDevices(inst, &phys_count, phys_list.data());
    VkPhysicalDevice phys = phys_list[0];

    uint32_t qf_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qf_count, nullptr);
    std::vector<VkQueueFamilyProperties> qfs(qf_count);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qf_count, qfs.data());
    uint32_t qf = 0;
    for (uint32_t i = 0; i < qf_count; ++i) {
        VkBool32 sup = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(phys, i, surface, &sup);
        if (sup && (qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { qf = i; break; }
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, qf, 1, &prio};
    const char* dev_exts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = dev_exts;

    VkDevice dev = VK_NULL_HANDLE;
    if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) {
        vkDestroySurfaceKHR(inst, surface, nullptr);
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=vkCreateDevice failed\n";
    }

    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(dev, qf, 0, &queue);

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surface, &caps);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX || extent.width == 0) {
        extent.width = static_cast<uint32_t>(ANativeWindow_getWidth(window));
        extent.height = static_cast<uint32_t>(ANativeWindow_getHeight(window));
    }
    uint32_t min_imgs = std::max(3u, caps.minImageCount);
    if (caps.maxImageCount > 0) min_imgs = std::min(min_imgs, caps.maxImageCount);

    VkSwapchainCreateInfoKHR swci{};
    swci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swci.surface = surface;
    swci.minImageCount = min_imgs;
    swci.imageFormat = VK_FORMAT_R8G8B8A8_UNORM;
    swci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    swci.imageExtent = extent;
    swci.imageArrayLayers = 1;
    swci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swci.preTransform = caps.currentTransform;
    swci.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    swci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swci.clipped = VK_TRUE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    if (vkCreateSwapchainKHR(dev, &swci, nullptr, &swapchain) != VK_SUCCESS) {
        vkDestroyDevice(dev, nullptr);
        vkDestroySurfaceKHR(inst, surface, nullptr);
        vkDestroyInstance(inst, nullptr);
        return "status=FAIL\nerror=vkCreateSwapchainKHR failed\n";
    }

    uint32_t img_count = 0;
    vkGetSwapchainImagesKHR(dev, swapchain, &img_count, nullptr);
    std::vector<VkImage> imgs(img_count);
    vkGetSwapchainImagesKHR(dev, swapchain, &img_count, imgs.data());

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qf};
    vkCreateCommandPool(dev, &cpci, nullptr, &pool);
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                     pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    vkAllocateCommandBuffers(dev, &cbai, &cmd);

    VkSemaphore acq_sem = VK_NULL_HANDLE, rend_sem = VK_NULL_HANDLE;
    VkSemaphoreCreateInfo smci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    vkCreateSemaphore(dev, &smci, nullptr, &acq_sem);
    vkCreateSemaphore(dev, &smci, nullptr, &rend_sem);

    int presented = 0;
    const uint64_t t_start = LiveConfigWatcher::NowNs();
    for (int f = 0; f < num_frames; ++f) {
        uint32_t idx = 0;
        VkResult acq = vkAcquireNextImageKHR(dev, swapchain, 500'000'000ULL, acq_sem, VK_NULL_HANDLE, &idx);
        if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) break;

        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkBeginCommandBuffer(cmd, &bi);

        Barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        // Animated clear color so each frame differs visually
        float phase = static_cast<float>(f % 30) / 30.0f;
        VkClearColorValue cc{{0.15f + 0.7f * phase, 0.25f, 0.85f - 0.6f * phase, 1.0f}};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cc, 1, &range);
        Barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        vkEndCommandBuffer(cmd);

        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.waitSemaphoreCount = 1;
        sub.pWaitSemaphores = &acq_sem;
        sub.pWaitDstStageMask = &stage;
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        sub.signalSemaphoreCount = 1;
        sub.pSignalSemaphores = &rend_sem;
        vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);

        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &rend_sem;
        pi.swapchainCount = 1;
        pi.pSwapchains = &swapchain;
        pi.pImageIndices = &idx;
        VkResult pres = vkQueuePresentKHR(queue, &pi);
        vkQueueWaitIdle(queue);
        if (pres == VK_SUCCESS || pres == VK_SUBOPTIMAL_KHR) presented++;

        // Pace source at ~30 FPS (33.3 ms per real frame) so ZeroFG 2x targets ~60 FPS
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    const double elapsed_s = (LiveConfigWatcher::NowNs() - t_start) / 1e9;

    vkDeviceWaitIdle(dev);
    vkDestroySemaphore(dev, acq_sem, nullptr);
    vkDestroySemaphore(dev, rend_sem, nullptr);
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroySwapchainKHR(dev, swapchain, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroySurfaceKHR(inst, surface, nullptr);
    vkDestroyInstance(inst, nullptr);

    std::ostringstream res;
    res << "status=" << (presented >= num_frames - 2 ? "PASS" : "FAIL") << "\n"
        << "extent=" << extent.width << "x" << extent.height << "\n"
        << "real_frames_presented=" << presented << "\n"
        << "elapsed_s=" << elapsed_s << "\n"
        << "source_fps=" << (elapsed_s > 0.0 ? presented / elapsed_s : 0.0) << "\n";
    ST_LOGI("LiveSwapchainTest: %s", res.str().c_str());
    return res.str();
}

} // namespace odinhub

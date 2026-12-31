// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#include "odin_vulkan_core.h"

#include <android/dlext.h>
#include <android/log.h>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <string>

#define HAL_EXPORT __attribute__((visibility("default")))
#define HAL_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "OdinHubHAL", __VA_ARGS__)
#define HAL_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "OdinHubHAL", __VA_ARGS__)

// Exact AOSP Android Hardware HAL ABI (hardware/hardware.h & hardware/hwvulkan.h)
extern "C" {

#define MAKE_TAG_CONSTANT(A, B, C, D) (((uint32_t)(A) << 24) | ((uint32_t)(B) << 16) | ((uint32_t)(C) << 8) | (uint32_t)(D))
#define HARDWARE_MODULE_TAG MAKE_TAG_CONSTANT('H', 'W', 'M', 'T')
#define HARDWARE_DEVICE_TAG MAKE_TAG_CONSTANT('H', 'W', 'D', 'T')
#define HARDWARE_MAKE_API_VERSION(maj, min) ((((maj) & 0xff) << 8) | ((min) & 0xff))
#define HARDWARE_MAKE_API_VERSION_2(maj, min, hdr) ((((uint32_t)(maj) & 0xff) << 24) | (((uint32_t)(min) & 0xff) << 16) | ((uint32_t)(hdr) & 0xffff))

#define HARDWARE_HAL_API_VERSION HARDWARE_MAKE_API_VERSION(1, 0)
#define HWVULKAN_HARDWARE_MODULE_ID "vulkan"
#define HWVULKAN_MODULE_API_VERSION_0_1 HARDWARE_MAKE_API_VERSION(0, 1)
#define HWVULKAN_DEVICE_API_VERSION_0_1 HARDWARE_MAKE_API_VERSION_2(0, 1, 0)
#define HWVULKAN_DEVICE_0 "vk0"

struct hw_module_t;
struct hw_device_t;

struct hw_module_methods_t {
    int (*open)(const struct hw_module_t* module, const char* id, struct hw_device_t** device);
};

struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    struct hw_module_methods_t* methods;
    void* dso;
#ifdef __LP64__
    uint64_t reserved[32 - 7];
#else
    uint32_t reserved[32 - 7];
#endif
};

struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    struct hw_module_t* module;
#ifdef __LP64__
    uint64_t reserved[12];
#else
    uint32_t reserved[12];
#endif
    int (*close)(struct hw_device_t* device);
};

struct hwvulkan_module_t {
    struct hw_module_t common;
};

struct hwvulkan_device_t {
    struct hw_device_t common;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties;
    PFN_vkCreateInstance CreateInstance;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
};

} // extern "C"

static_assert(sizeof(hw_module_t) == 248, "hw_module_t must match Android LP64 HAL ABI (248 bytes)");
static_assert(sizeof(hw_device_t) == 120, "hw_device_t must match Android LP64 HAL ABI (120 bytes)");

namespace {

std::once_flag g_base_once;
void* g_base_lib = nullptr;
hwvulkan_module_t* g_base_hmi = nullptr;
hwvulkan_device_t* g_base_dev = nullptr;

extern "C" {
HAL_EXPORT extern hwvulkan_module_t HMI;
}

void* OpenBaseHalLibrary(const char* path) {
    // 1. Direct dlopen works inside libadrenotools SHARED child-of-sphal namespace and shell.
    void* h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (h) return h;
    const char* err1 = dlerror();

    // 2. Fallback: open explicitly in Android's exported "sphal" or "vendor" namespace via android_dlopen_ext
    //    (covers ISOLATED custom driver namespaces that don't inherit sphal permitted_paths).
    using PFN_get_ns = android_namespace_t* (*)(const char*);
    auto get_ns = reinterpret_cast<PFN_get_ns>(dlsym(RTLD_DEFAULT, "android_get_exported_namespace"));
    if (!get_ns) {
        get_ns = reinterpret_cast<PFN_get_ns>(dlsym(RTLD_DEFAULT, "__loader_android_get_exported_namespace"));
    }
    if (!get_ns) {
        void* dla = dlopen("libdl_android.so", RTLD_NOW | RTLD_LOCAL);
        if (dla) {
            get_ns = reinterpret_cast<PFN_get_ns>(dlsym(dla, "android_get_exported_namespace"));
        }
    }
    if (get_ns) {
        const char* ns_names[] = {"sphal", "vendor"};
        for (const char* ns_name : ns_names) {
            android_namespace_t* ns = get_ns(ns_name);
            if (!ns) continue;
            android_dlextinfo ext{};
            ext.flags = ANDROID_DLEXT_USE_NAMESPACE;
            ext.library_namespace = ns;
            h = android_dlopen_ext(path, RTLD_NOW | RTLD_LOCAL, &ext);
            if (h) {
                HAL_LOGI("Opened %s via android_dlopen_ext(ns=%s)", path, ns_name);
                return h;
            }
        }
    }
    HAL_LOGI("dlopen(%s) failed: %s", path, err1 ? err1 : "unknown");
    return nullptr;
}

bool EnsureBaseHalLoaded() {
    std::call_once(g_base_once, []() {
        std::string self_dir;
        Dl_info info{};
        if (dladdr(reinterpret_cast<void*>(&EnsureBaseHalLoaded), &info) && info.dli_fname) {
            std::string path(info.dli_fname);
            auto slash = path.find_last_of('/');
            if (slash != std::string::npos) self_dir = path.substr(0, slash + 1);
        }

        const char* env_driver = std::getenv("ODINHUB_BASE_DRIVER");
        std::string sibling = self_dir.empty() ? "" : (self_dir + "libvulkan_base.so");

        // Inside libadrenotools's driverNs (child of sphal), plain dlopen bypasses hook_android_dlopen_ext
        // and directly opens the real Qualcomm Adreno HAL driver.
        const char* candidates[] = {
            env_driver,
            sibling.empty() ? nullptr : sibling.c_str(),
            "/vendor/lib64/hw/vulkan.adreno.so",
            "hw/vulkan.adreno.so",
            "vulkan.adreno.so",
            "/vendor/lib64/hw/vulkan.sun.so",
            "/vendor/lib64/hw/vulkan.kalama.so",
            "/vendor/lib64/hw/vulkan.kona.so",
        };

        for (const char* path : candidates) {
            if (!path || !*path) continue;
            void* h = OpenBaseHalLibrary(path);
            if (!h) {
                continue;
            }
            auto* hmi = reinterpret_cast<hwvulkan_module_t*>(dlsym(h, "HMI"));
            if (!hmi || hmi == &HMI || !hmi->common.methods || !hmi->common.methods->open) {
                HAL_LOGI("No valid distinct HMI in %s", path);
                dlclose(h);
                continue;
            }
            hw_device_t* raw_dev = nullptr;
            int rc = hmi->common.methods->open(&hmi->common, HWVULKAN_DEVICE_0, &raw_dev);
            if (rc != 0 || !raw_dev) {
                HAL_LOGE("Base HMI open(%s) failed: %d", path, rc);
                dlclose(h);
                continue;
            }
            auto* vkdev = reinterpret_cast<hwvulkan_device_t*>(raw_dev);
            if (!vkdev->GetInstanceProcAddr || !vkdev->CreateInstance) {
                HAL_LOGE("Base hwvulkan_device_t missing entry points in %s", path);
                if (raw_dev->close) raw_dev->close(raw_dev);
                dlclose(h);
                continue;
            }
            g_base_lib = h;
            g_base_hmi = hmi;
            g_base_dev = vkdev;
            odinhub::SetHalBaseProcs(vkdev->CreateInstance, vkdev->GetInstanceProcAddr);
            HAL_LOGI("Loaded underlying Android Vulkan HAL: %s (%s)",
                     path, hmi->common.name ? hmi->common.name : "unknown");
            return;
        }
        HAL_LOGE("Failed to open any underlying Android Vulkan HAL driver!");
    });
    return g_base_dev != nullptr;
}

VKAPI_ATTR VkResult VKAPI_CALL HalEnumerateInstanceExtensionProperties(
        const char* pLayerName, uint32_t* pPropertyCount, VkExtensionProperties* pProperties) {
    if (!EnsureBaseHalLoaded() || !g_base_dev->EnumerateInstanceExtensionProperties) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    return g_base_dev->EnumerateInstanceExtensionProperties(pLayerName, pPropertyCount, pProperties);
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL HalGetInstanceProcAddr(VkInstance instance, const char* pName) {
    if (!EnsureBaseHalLoaded()) return nullptr;
    if (pName && std::strcmp(pName, "vkGetInstanceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(HalGetInstanceProcAddr);
    }
    return odinhub::GetInstanceProcAddrCore(instance, pName, g_base_dev->GetInstanceProcAddr, true);
}

int HalCloseDevice(struct hw_device_t* device) {
    delete reinterpret_cast<hwvulkan_device_t*>(device);
    return 0;
}

int HalOpenDevice(const struct hw_module_t* module, const char* id, struct hw_device_t** device) {
    if (!id || std::strcmp(id, HWVULKAN_DEVICE_0) != 0 || !device) return -EINVAL;
    if (!EnsureBaseHalLoaded()) return -ENOENT;

    auto* dev = new hwvulkan_device_t{};
    dev->common.tag = HARDWARE_DEVICE_TAG;
    dev->common.version = HWVULKAN_DEVICE_API_VERSION_0_1;
    dev->common.module = const_cast<hw_module_t*>(module);
    dev->common.close = HalCloseDevice;
    dev->EnumerateInstanceExtensionProperties = HalEnumerateInstanceExtensionProperties;
    dev->CreateInstance = odinhub::HalCreateInstance;
    dev->GetInstanceProcAddr = HalGetInstanceProcAddr;

    *device = &dev->common;
    HAL_LOGI("Opened OdinHub Vulkan HAL wrapper device (vk0)");
    return 0;
}

hw_module_methods_t g_hal_methods = {
    .open = HalOpenDevice,
};

} // namespace

extern "C" {

// Official Android Vulkan HAL entry point (loaded by libvulkan.so & libadrenotools!)
HAL_EXPORT hwvulkan_module_t HMI = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "OdinHub Vulkan HAL Wrapper (AMD FSR1 RCAS)",
        .author = "Odin Hub",
        .methods = &g_hal_methods,
        .dso = nullptr,
        .reserved = {},
    },
};

// Also keep desktop Vulkan ICD symbols for Wine/Linux containers
HAL_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t* pSupportedVersion) {
    if (pSupportedVersion && *pSupportedVersion > 5) *pSupportedVersion = 5;
    return VK_SUCCESS;
}

HAL_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* pName) {
    return HalGetInstanceProcAddr(instance, pName);
}

} // extern "C"

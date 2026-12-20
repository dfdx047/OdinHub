#include "odin_vulkan_core.h"

#include <android/log.h>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <string>

#define ICD_EXPORT __attribute__((visibility("default")))
#define ICD_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "OdinHubICD", __VA_ARGS__)
#define ICD_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "OdinHubICD", __VA_ARGS__)

namespace {

using PFN_vk_icdNegotiateLoaderICDInterfaceVersion = VkResult(VKAPI_PTR*)(uint32_t*);
using PFN_vk_icdGetInstanceProcAddr = PFN_vkVoidFunction(VKAPI_PTR*)(VkInstance, const char*);
using PFN_vk_icdGetPhysicalDeviceProcAddr = PFN_vkVoidFunction(VKAPI_PTR*)(VkInstance, const char*);

std::once_flag g_load_once;
void* g_base_lib = nullptr;
PFN_vk_icdNegotiateLoaderICDInterfaceVersion g_base_negotiate = nullptr;
PFN_vk_icdGetInstanceProcAddr g_base_gipa = nullptr;
PFN_vk_icdGetPhysicalDeviceProcAddr g_base_gpda = nullptr;

void EnsureBaseDriverLoaded() {
    std::call_once(g_load_once, []() {
        std::string self_dir;
        Dl_info info{};
        if (dladdr(reinterpret_cast<void*>(&EnsureBaseDriverLoaded), &info) && info.dli_fname) {
            std::string path(info.dli_fname);
            auto slash = path.find_last_of('/');
            if (slash != std::string::npos) self_dir = path.substr(0, slash + 1);
        }

        const char* env_driver = std::getenv("ODINHUB_BASE_DRIVER");
        std::string sibling = self_dir.empty() ? "" : (self_dir + "libvulkan_base.so");

        const char* candidates[] = {
            env_driver,
            sibling.empty() ? nullptr : sibling.c_str(),
            "/vendor/lib64/hw/vulkan.adreno.so",
            "/vendor/lib64/hw/vulkan.kalama.so",
            "/vendor/lib64/hw/vulkan.sun.so",
            "/vendor/lib64/hw/vulkan.kona.so",
        };

        for (const char* path : candidates) {
            if (!path || !*path) continue;
            void* h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
            if (!h) continue;
            auto gipa = reinterpret_cast<PFN_vk_icdGetInstanceProcAddr>(dlsym(h, "vk_icdGetInstanceProcAddr"));
            if (!gipa) gipa = reinterpret_cast<PFN_vk_icdGetInstanceProcAddr>(dlsym(h, "vkGetInstanceProcAddr"));
            if (gipa) {
                g_base_lib = h;
                g_base_gipa = gipa;
                g_base_gpda = reinterpret_cast<PFN_vk_icdGetPhysicalDeviceProcAddr>(dlsym(h, "vk_icdGetPhysicalDeviceProcAddr"));
                g_base_negotiate = reinterpret_cast<PFN_vk_icdNegotiateLoaderICDInterfaceVersion>(
                    dlsym(h, "vk_icdNegotiateLoaderICDInterfaceVersion"));
                odinhub::SetIcdBaseGetInstanceProcAddr(g_base_gipa);
                ICD_LOGI("Loaded base Vulkan ICD: %s", path);
                return;
            }
            dlclose(h);
        }
        ICD_LOGE("Failed to load any underlying Vulkan ICD driver");
    });
}

} // namespace

extern "C" {

ICD_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t* pSupportedVersion) {
    EnsureBaseDriverLoaded();
    if (g_base_negotiate) return g_base_negotiate(pSupportedVersion);
    if (pSupportedVersion && *pSupportedVersion > 5) *pSupportedVersion = 5;
    return VK_SUCCESS;
}

ICD_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* pName) {
    EnsureBaseDriverLoaded();
    if (!pName) return nullptr;
    if (std::strcmp(pName, "vk_icdGetInstanceProcAddr") == 0 || std::strcmp(pName, "vkGetInstanceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(vk_icdGetInstanceProcAddr);
    }
    return odinhub::GetInstanceProcAddrCore(instance, pName, g_base_gipa, true);
}

ICD_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetPhysicalDeviceProcAddr(VkInstance instance, const char* pName) {
    EnsureBaseDriverLoaded();
    if (g_base_gpda) return g_base_gpda(instance, pName);
    return nullptr;
}

} // extern "C"

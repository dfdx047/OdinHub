#pragma once

#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>

namespace odinhub {

// Unified Vulkan hook entry points shared by:
//  1) libVkLayer_odinhub.so (Vulkan Layer: gpu_debug_layers / Wine implicit_layer.d)
//  2) libvulkan_odinhub.so  (Adrenotools ICD wrapper around vulkan.adreno.so / Turnip)

PFN_vkVoidFunction GetInstanceProcAddrCore(VkInstance instance,
                                           const char* pName,
                                           PFN_vkGetInstanceProcAddr next_gipa,
                                           bool is_icd_wrapper);

PFN_vkVoidFunction GetDeviceProcAddrCore(VkDevice device, const char* pName);

// ICD wrapper registers its underlying driver's vk_icdGetInstanceProcAddr before first call.
void SetIcdBaseGetInstanceProcAddr(PFN_vkGetInstanceProcAddr base_gipa);

} // namespace odinhub

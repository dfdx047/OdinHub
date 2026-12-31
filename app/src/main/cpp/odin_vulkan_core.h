// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#pragma once

#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>

namespace odinhub {

// Unified Vulkan hook entry points shared by:
//  1) libVkLayer_odinhub.so (Vulkan Layer: gpu_debug_layers / Wine implicit_layer.d — ZeroFG v1.3 + FSR1 RCAS)
//  2) libvulkan_odinhub.so  (Android HAL HMI / Adrenotools Driver Wrapper — AMD FSR1 RCAS)

PFN_vkVoidFunction GetInstanceProcAddrCore(VkInstance instance,
                                           const char* pName,
                                           PFN_vkGetInstanceProcAddr next_gipa,
                                           bool is_hal_wrapper);

PFN_vkVoidFunction GetDeviceProcAddrCore(VkDevice device, const char* pName);

// Android HAL wrapper (HMI) registers the underlying hwvulkan_device_t entry points.
void SetHalBaseProcs(PFN_vkCreateInstance base_create_instance,
                     PFN_vkGetInstanceProcAddr base_gipa);

// Direct CreateInstance entry point for hwvulkan_device_t::CreateInstance.
VKAPI_ATTR VkResult VKAPI_CALL HalCreateInstance(const VkInstanceCreateInfo* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator,
                                                 VkInstance* pInstance);

} // namespace odinhub

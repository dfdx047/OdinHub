// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#pragma once

#include <cstdint>
#include <vulkan/vulkan.h>

namespace odinhub {

struct RcasDispatch {
    PFN_vkCreateShaderModule CreateShaderModule = nullptr;
    PFN_vkDestroyShaderModule DestroyShaderModule = nullptr;
    PFN_vkCreateDescriptorSetLayout CreateDescriptorSetLayout = nullptr;
    PFN_vkDestroyDescriptorSetLayout DestroyDescriptorSetLayout = nullptr;
    PFN_vkCreatePipelineLayout CreatePipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout DestroyPipelineLayout = nullptr;
    PFN_vkCreateComputePipelines CreateComputePipelines = nullptr;
    PFN_vkDestroyPipeline DestroyPipeline = nullptr;
    PFN_vkCreateDescriptorPool CreateDescriptorPool = nullptr;
    PFN_vkDestroyDescriptorPool DestroyDescriptorPool = nullptr;
    PFN_vkAllocateDescriptorSets AllocateDescriptorSets = nullptr;
    PFN_vkUpdateDescriptorSets UpdateDescriptorSets = nullptr;
    PFN_vkCmdBindPipeline CmdBindPipeline = nullptr;
    PFN_vkCmdBindDescriptorSets CmdBindDescriptorSets = nullptr;
    PFN_vkCmdPushConstants CmdPushConstants = nullptr;
    PFN_vkCmdDispatch CmdDispatch = nullptr;
};

class OdinRcasPass {
public:
    OdinRcasPass() = default;
    ~OdinRcasPass();

    OdinRcasPass(const OdinRcasPass&) = delete;
    OdinRcasPass& operator=(const OdinRcasPass&) = delete;

    bool Init(VkDevice device, PFN_vkGetDeviceProcAddr get_device_proc_addr);
    void Destroy();

    // Records FSR1 RCAS compute sharpening from inputView (GENERAL) -> outputView (GENERAL).
    bool Record(VkCommandBuffer cmd,
                uint32_t frame_slot,
                VkImageView input_view,
                VkImageView output_view,
                uint32_t width,
                uint32_t height,
                float sharpness,
                uint32_t mode);

    bool IsReady() const { return ready_; }

    static constexpr uint32_t kMaxSlots = 4;

private:
    VkDevice device_ = VK_NULL_HANDLE;
    RcasDispatch fn_{};
    VkDescriptorSetLayout ds_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipe_layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkDescriptorPool ds_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet ds_sets_[kMaxSlots] = {};
    bool ready_ = false;
};

} // namespace odinhub

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#include "odin_rcas_pass.h"
#include "fsr_rcas_spv.h"

#include <android/log.h>
#include <cstring>

#define RCAS_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "OdinHubRCAS", __VA_ARGS__)
#define RCAS_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "OdinHubRCAS", __VA_ARGS__)

namespace odinhub {

namespace {
struct RcasPushConstants {
    uint32_t width;
    uint32_t height;
    float sharpness;
    uint32_t mode;
};
} // namespace

OdinRcasPass::~OdinRcasPass() {
    Destroy();
}

bool OdinRcasPass::Init(VkDevice device, PFN_vkGetDeviceProcAddr gdpa) {
    if (ready_) return true;
    if (device == VK_NULL_HANDLE || !gdpa) return false;
    device_ = device;

#define LOAD_FN(name)                                                               \
    fn_.name = reinterpret_cast<PFN_vk##name>(gdpa(device_, "vk" #name));           \
    if (!fn_.name) {                                                                \
        RCAS_LOGE("Failed to load vk" #name);                                       \
        return false;                                                               \
    }

    LOAD_FN(CreateShaderModule);
    LOAD_FN(DestroyShaderModule);
    LOAD_FN(CreateDescriptorSetLayout);
    LOAD_FN(DestroyDescriptorSetLayout);
    LOAD_FN(CreatePipelineLayout);
    LOAD_FN(DestroyPipelineLayout);
    LOAD_FN(CreateComputePipelines);
    LOAD_FN(DestroyPipeline);
    LOAD_FN(CreateDescriptorPool);
    LOAD_FN(DestroyDescriptorPool);
    LOAD_FN(AllocateDescriptorSets);
    LOAD_FN(UpdateDescriptorSets);
    LOAD_FN(CmdBindPipeline);
    LOAD_FN(CmdBindDescriptorSets);
    LOAD_FN(CmdPushConstants);
    LOAD_FN(CmdDispatch);
#undef LOAD_FN

    VkDescriptorSetLayoutBinding bindings[2] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo dsl_ci{};
    dsl_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl_ci.bindingCount = 2;
    dsl_ci.pBindings = bindings;
    if (fn_.CreateDescriptorSetLayout(device_, &dsl_ci, nullptr, &ds_layout_) != VK_SUCCESS) {
        RCAS_LOGE("vkCreateDescriptorSetLayout failed");
        Destroy();
        return false;
    }

    VkPushConstantRange pc_range{};
    pc_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pc_range.offset = 0;
    pc_range.size = sizeof(RcasPushConstants);

    VkPipelineLayoutCreateInfo pl_ci{};
    pl_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl_ci.setLayoutCount = 1;
    pl_ci.pSetLayouts = &ds_layout_;
    pl_ci.pushConstantRangeCount = 1;
    pl_ci.pPushConstantRanges = &pc_range;
    if (fn_.CreatePipelineLayout(device_, &pl_ci, nullptr, &pipe_layout_) != VK_SUCCESS) {
        RCAS_LOGE("vkCreatePipelineLayout failed");
        Destroy();
        return false;
    }

    VkShaderModuleCreateInfo sm_ci{};
    sm_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    sm_ci.codeSize = kFsrRcasSpv_size;
    sm_ci.pCode = kFsrRcasSpv;
    VkShaderModule shader = VK_NULL_HANDLE;
    if (fn_.CreateShaderModule(device_, &sm_ci, nullptr, &shader) != VK_SUCCESS) {
        RCAS_LOGE("vkCreateShaderModule failed");
        Destroy();
        return false;
    }

    VkComputePipelineCreateInfo cp_ci{};
    cp_ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp_ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp_ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp_ci.stage.module = shader;
    cp_ci.stage.pName = "main";
    cp_ci.layout = pipe_layout_;
    VkResult pipe_res = fn_.CreateComputePipelines(device_, VK_NULL_HANDLE, 1, &cp_ci, nullptr, &pipeline_);
    fn_.DestroyShaderModule(device_, shader, nullptr);
    if (pipe_res != VK_SUCCESS) {
        RCAS_LOGE("vkCreateComputePipelines failed (%d)", pipe_res);
        Destroy();
        return false;
    }

    VkDescriptorPoolSize pool_size{};
    pool_size.type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    pool_size.descriptorCount = 2 * kMaxSlots;

    VkDescriptorPoolCreateInfo dp_ci{};
    dp_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dp_ci.maxSets = kMaxSlots;
    dp_ci.poolSizeCount = 1;
    dp_ci.pPoolSizes = &pool_size;
    if (fn_.CreateDescriptorPool(device_, &dp_ci, nullptr, &ds_pool_) != VK_SUCCESS) {
        RCAS_LOGE("vkCreateDescriptorPool failed");
        Destroy();
        return false;
    }

    VkDescriptorSetLayout layouts[kMaxSlots];
    for (uint32_t i = 0; i < kMaxSlots; ++i) layouts[i] = ds_layout_;
    VkDescriptorSetAllocateInfo ds_ai{};
    ds_ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ds_ai.descriptorPool = ds_pool_;
    ds_ai.descriptorSetCount = kMaxSlots;
    ds_ai.pSetLayouts = layouts;
    if (fn_.AllocateDescriptorSets(device_, &ds_ai, ds_sets_) != VK_SUCCESS) {
        RCAS_LOGE("vkAllocateDescriptorSets failed");
        Destroy();
        return false;
    }

    ready_ = true;
    RCAS_LOGI("FSR1 RCAS compute pipeline initialized");
    return true;
}

void OdinRcasPass::Destroy() {
    if (device_ != VK_NULL_HANDLE) {
        if (ds_pool_ && fn_.DestroyDescriptorPool) fn_.DestroyDescriptorPool(device_, ds_pool_, nullptr);
        if (pipeline_ && fn_.DestroyPipeline) fn_.DestroyPipeline(device_, pipeline_, nullptr);
        if (pipe_layout_ && fn_.DestroyPipelineLayout) fn_.DestroyPipelineLayout(device_, pipe_layout_, nullptr);
        if (ds_layout_ && fn_.DestroyDescriptorSetLayout) fn_.DestroyDescriptorSetLayout(device_, ds_layout_, nullptr);
    }
    ds_pool_ = VK_NULL_HANDLE;
    pipeline_ = VK_NULL_HANDLE;
    pipe_layout_ = VK_NULL_HANDLE;
    ds_layout_ = VK_NULL_HANDLE;
    std::memset(ds_sets_, 0, sizeof(ds_sets_));
    device_ = VK_NULL_HANDLE;
    ready_ = false;
}

bool OdinRcasPass::Record(VkCommandBuffer cmd,
                          uint32_t frame_slot,
                          VkImageView input_view,
                          VkImageView output_view,
                          uint32_t width,
                          uint32_t height,
                          float sharpness,
                          uint32_t mode) {
    if (!ready_ || cmd == VK_NULL_HANDLE || input_view == VK_NULL_HANDLE || output_view == VK_NULL_HANDLE) {
        return false;
    }
    VkDescriptorSet ds = ds_sets_[frame_slot % kMaxSlots];

    VkDescriptorImageInfo in_info{};
    in_info.imageView = input_view;
    in_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo out_info{};
    out_info.imageView = output_view;
    out_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet writes[2] = {};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = ds;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[0].pImageInfo = &in_info;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = ds;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &out_info;

    fn_.UpdateDescriptorSets(device_, 2, writes, 0, nullptr);

    fn_.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_);
    fn_.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_layout_, 0, 1, &ds, 0, nullptr);

    RcasPushConstants pc{width, height, sharpness, mode};
    fn_.CmdPushConstants(cmd, pipe_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    uint32_t gx = (width + 7u) / 8u;
    uint32_t gy = (height + 7u) / 8u;
    fn_.CmdDispatch(cmd, gx, gy, 1);
    return true;
}

} // namespace odinhub

// Stored inside PipelineDesc so the chain lives until pipeline creation.
struct WaveStage {
    VkPipelineShaderStageRequiredSubgroupSizeCreateInfoEXT request;

    int32_t bind(VkPipelineShaderStageCreateInfo& stage, uint8_t key) {
        if (::wave::active(key)) {
            request = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO_EXT,
                       const_cast<void*>(stage.pNext), 32};  // Header 243 declares this input link void*.
            stage.pNext = &request;
        }
        return ::wave::alpha(key);
    }
};

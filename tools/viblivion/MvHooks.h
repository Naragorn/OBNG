#pragma once
#include "MvPlan.h"
namespace rhi::vk::mv {
bool requested();
bool proof();
bool tracing();
void openTrace();
bool available(VulkanDevice&);
void start(VulkanDevice&);
void stop(VulkanDevice&);
void event(VulkanDevice&, const char*);
void cancel(VulkanDevice&);
void shaders(VulkanDevice&, ShaderModule&, const VkShaderModuleCreateInfo&, const std::string&, const std::string&, bool);
bool recording(const VulkanDevice&);
bool layered(VulkanDevice&, const GpuImage&);
void views(VulkanDevice&, GpuImage&, const FormatInfo&);
bool begin(VulkanDevice&, const VkRenderingInfo&);
bool end(VulkanDevice&);
bool barrier(VulkanDevice&, const GpuImage&, const VkImageMemoryBarrier2&);
bool query(VulkanDevice&, VkQueryPool, uint32_t, bool, VkQueryControlFlags = 0);
bool blit(VulkanDevice&, const GpuImage&, VkImageLayout, const GpuImage&, VkImageLayout, const VkImageBlit&, VkFilter);
bool draw(VulkanDevice&, const ShaderModule&, const ShaderModule&, const PipelineKey&, bool, uint32_t, uint32_t, int32_t);
extern thread_local VkPipelineLayout building;
}

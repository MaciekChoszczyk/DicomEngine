#pragma once
#include "VulkanDevice.h"

#include <vulkan/vulkan.h>
#include <string>
#include <vector>

class VulkanComputePipeline {
public:
	VulkanComputePipeline(VulkanDevice& vulkanDevice, const std::string& computeShaderPath
		, VkDescriptorSetLayout descriptorSetLayout, uint32_t pushConstantSize);

	~VulkanComputePipeline() noexcept;

	VulkanComputePipeline(const VulkanComputePipeline&) = delete;
	VulkanComputePipeline& operator=(const VulkanComputePipeline&) = delete;

	VkPipelineLayout getPipelineLayout() const noexcept { return pipelineLayout; }
	VkPipeline getPipeline() const noexcept { return pipeline; }
private:
	VulkanDevice& vulkanDevice;

	VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
	VkPipeline pipeline = VK_NULL_HANDLE;

	VkShaderModule createShaderModule(const std::vector<char>& code);
	static std::vector<char> readFile(const std::string& filePath);
	void createComputePipeline(const std::string& computeShaderPath, VkDescriptorSetLayout descriptorSetLayout, uint32_t pushConstantSize);
};
#pragma once

#include "VulkanTypes.h"
#include <VulkanDevice.h>
#include <VulkanRenderPass.h>
#include "Vertex.h"


#include <vulkan/vulkan.h>

#include <string>
#include <vector>


class VulkanPipeline {
public:
	VulkanPipeline(VulkanDevice& vulkanDevice, VulkanRenderPass& vulkanRenderPass, const std::string& vertShaderPath, const std::string& fragShaderPath);
	~VulkanPipeline() noexcept;

	VulkanPipeline(const VulkanPipeline&) = delete;
	VulkanPipeline& operator=(const VulkanPipeline&) = delete;

	VkPipelineLayout getPipelineLayout() const noexcept { return pipelineLayout; }
	VkPipeline getPipeline() const noexcept { return pipeline; }
	VkDescriptorSetLayout getDescriptorSetLayout() const { return descriptorSetLayout; }

private:
	VulkanDevice& vulkanDevice;

	VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
	VkPipeline pipeline = VK_NULL_HANDLE;
	VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;


	VkShaderModule createShaderModule(const std::vector<char>& code);

	static std::vector<char> readFile(const std::string& filePath);

	void createGraphicsPipeline(
		const VulkanRenderPass& vulkanRenderPass,
		const std::string& vertShaderPath,
		const std::string& fragSaderPath
	);

	
};
#pragma once

#include <VulkanDevice.h>

class VulkanRenderPass {
public:

	VulkanRenderPass(VulkanDevice& vulkanDevice, VkFormat imageFormat);
	~VulkanRenderPass() noexcept;

	VulkanRenderPass(const VulkanRenderPass&) = delete;
	VulkanRenderPass& operator=(const VulkanRenderPass&) = delete;

	VkRenderPass getRenderPass() const noexcept{ return  renderPass; }

private:
	VulkanDevice& vulkanDevice;
	VkRenderPass renderPass = VK_NULL_HANDLE;

	void createRenderPass(VkFormat imageFormat);

};

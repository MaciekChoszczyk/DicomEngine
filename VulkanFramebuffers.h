#pragma once

#include <vector>
#include <vulkan/vulkan.h>
#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanRenderPass.h"

class VulkanFramebuffers {
public:
	VulkanFramebuffers(VulkanDevice& vulkanDevice, const VulkanSwapChain& vulkanSwapChain
	, const VulkanRenderPass& vulkanRenderPass);

	~VulkanFramebuffers() noexcept;

	VulkanFramebuffers(const VulkanFramebuffers&) = delete;
	VulkanFramebuffers& operator=(const VulkanFramebuffers&) = delete;

	const std::vector<VkFramebuffer>& getFramebuffers() const noexcept { return framebuffers; }
private:

	VulkanDevice& vulkanDevice;
	std::vector<VkFramebuffer> framebuffers;

	void createFramebuffers(const VulkanSwapChain& vulkanSwapChain, const VulkanRenderPass& vulkanRenderPass);
};
#pragma once

#include "platform/glfw/VulkanWindow.h"
#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanFramebuffers.h"
#include "VulkanRenderPass.h"

#include <vulkan/vulkan.h>

#include <vector>

class VulkanRenderer {
public:
	static constexpr int MAX_FRAMES_IN_FLIGHT = 2;

	VulkanRenderer(VulkanDevice& vulkanDevice, VulkanSwapChain& vulkanSwapChain, VulkanWindow& vulkanWindow);
	~VulkanRenderer() noexcept;

	VulkanRenderer(const VulkanRenderer&) = delete;
	VulkanRenderer& operator=(const VulkanRenderer&) = delete;

	VkCommandBuffer beginFrame();
	void endFrame();
	void beginSwapChainRenderPass(VkCommandBuffer commandBuffer, const VulkanRenderPass& vulkanRenderPass,
		const VulkanFramebuffers& vulkanFramebuffers);
	void endSwapChainRenderPass(VkCommandBuffer commandBuffer);

	void blitToSwapChain(VkCommandBuffer commandBuffer, VkImage sourceImage);
	
	uint32_t getCurrentImageIndex() const noexcept { return currentImageIndex; }
private:
	VulkanDevice& vulkanDevice;
	VulkanSwapChain& vulkanSwapChain;
	VulkanWindow& vulkanWindow;

	VkCommandPool commandPool = VK_NULL_HANDLE;
	std::vector<VkCommandBuffer> commandBuffers;
	std::vector<VkSemaphore> imageAvailableSemaphores;
	std::vector<VkSemaphore> renderFinishedSemaphores;
	std::vector<VkFence> inFlightFences;
	std::vector<VkFence> imagesInFlight;

	uint32_t currentFrame = 0;
	uint32_t currentImageIndex = 0;
	bool isFrameStarted = false;

	void createCommandPool();
	void createCommandBuffers();
	void createSyncObjects();
	void freeCommandBuffers();
};
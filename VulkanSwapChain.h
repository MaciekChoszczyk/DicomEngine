#pragma once

#include <VulkanDevice.h>
#include <VulkanWindow.h>

#include <vector>
#include <stdexcept>
#include <numeric>
#include <algorithm>

struct SwapChainSupportDetails {
	VkSurfaceCapabilitiesKHR capabilities;
	std::vector<VkSurfaceFormatKHR> formats;
	std::vector<VkPresentModeKHR> presentModes;
};

class VulkanSwapChain {
public:
	VulkanSwapChain(VulkanDevice& vulkanDevice, VulkanWindow& vulkanWindow);
	~VulkanSwapChain() noexcept;

	VulkanSwapChain(const VulkanSwapChain&) = delete;
	VulkanSwapChain& operator=(const VulkanSwapChain&) = delete;

	VkSwapchainKHR getSwapChain() const noexcept { return swapChain; }
	VkExtent2D getExtent() const noexcept { return swapChainExtent; }
	const std::vector<VkImageView>& getImageViews() const noexcept { return swapChainImageViews; }
	VkFormat getImageFormat() const noexcept { return swapChainImageFormat; }

	const std::vector<VkImage>& getImages() const noexcept { return swapChainImages; }

private:
	VulkanDevice& vulkanDevice;
	VulkanWindow& vulkanWindow;
	 
	VkSwapchainKHR swapChain = VK_NULL_HANDLE;
	std::vector<VkImage> swapChainImages;
	VkFormat swapChainImageFormat;
	VkExtent2D swapChainExtent;
	std::vector<VkImageView> swapChainImageViews;

	SwapChainSupportDetails querySwapChainSupport();

	VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);

	VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& avaiablePresentModes);

	VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);

	void createSwapChain();
	void createImageViews();
};
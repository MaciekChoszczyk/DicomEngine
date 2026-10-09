#include <VulkanSwapChain.h>

VulkanSwapChain::VulkanSwapChain(VulkanDevice& vulkanDevice, VulkanWindow& vulkanWindow) 
: vulkanDevice(vulkanDevice), vulkanWindow(vulkanWindow){
	createSwapChain();
	createImageViews();
}

VulkanSwapChain::~VulkanSwapChain() {
	for (auto imageView : swapChainImageViews) {
		vkDestroyImageView(vulkanDevice.getDevice(), imageView, nullptr);
	}

	if (swapChain != VK_NULL_HANDLE) {
		vkDestroySwapchainKHR(vulkanDevice.getDevice(), swapChain, nullptr);
	}
}

SwapChainSupportDetails VulkanSwapChain::querySwapChainSupport() {

	SwapChainSupportDetails swapChainSupportDetails{};

	if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vulkanDevice.getPhysicalDevice(), vulkanDevice.getSurface(),
		&swapChainSupportDetails.capabilities) != VK_SUCCESS) {
		throw std::runtime_error("failed to get physical device surface capabilities");
	}
	
	uint32_t surfaceFormatCount = 0;
	
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(vulkanDevice.getPhysicalDevice(), vulkanDevice.getSurface(), &surfaceFormatCount, nullptr) != VK_SUCCESS) {
		throw std::runtime_error("failed to get surfaceFormatCount");
	}

	if (surfaceFormatCount == 0) {
		throw std::runtime_error("no surface formats found");
	}

	swapChainSupportDetails.formats.resize(surfaceFormatCount);

	if (vkGetPhysicalDeviceSurfaceFormatsKHR(vulkanDevice.getPhysicalDevice(),
		vulkanDevice.getSurface(), &surfaceFormatCount, swapChainSupportDetails.formats.data()) != VK_SUCCESS) {
		throw std::runtime_error("failed to get surfaceFormats");
	}

	uint32_t presentModeCount = 0;
	if (vkGetPhysicalDeviceSurfacePresentModesKHR(vulkanDevice.getPhysicalDevice(), vulkanDevice.getSurface(),
		&presentModeCount, nullptr) != VK_SUCCESS) {
		throw std::runtime_error("failed to get presentModeCount");
	}

	if (presentModeCount == 0) {
		throw std::runtime_error("no present modes found");
	}

	swapChainSupportDetails.presentModes.resize(presentModeCount);

	if (vkGetPhysicalDeviceSurfacePresentModesKHR(vulkanDevice.getPhysicalDevice(), vulkanDevice.getSurface(),
		&presentModeCount, swapChainSupportDetails.presentModes.data()) != VK_SUCCESS) {
		throw std::runtime_error("failed to get presentModes");
	}

	return swapChainSupportDetails;
}

VkSurfaceFormatKHR VulkanSwapChain::chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats) {
	for (const auto& availableFormat : availableFormats) {
		if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB &&
			availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			return availableFormat;
		}
	}

	return availableFormats[0];
}

VkPresentModeKHR VulkanSwapChain::chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes) {
	//return VK_PRESENT_MODE_FIFO_KHR;
	for (const auto& availablePresentMode : availablePresentModes) {
		if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) {
			return availablePresentMode;
		}
	}

	return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D VulkanSwapChain::chooseSwapExtent(const VkSurfaceCapabilitiesKHR& surfaceCapabilities) {
	if (surfaceCapabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
		return surfaceCapabilities.currentExtent;
	}

	int width = 0;
	int height = 0;

	glfwGetFramebufferSize(vulkanWindow.getGLFWwindow(), &width, &height);

	VkExtent2D actualExtent = {
		static_cast<uint32_t>(width),
		static_cast<uint32_t>(height)
	};

	actualExtent.width = std::clamp(
		actualExtent.width,
		surfaceCapabilities.minImageExtent.width,
		surfaceCapabilities.maxImageExtent.width
	);

	actualExtent.height = std::clamp(
		actualExtent.height,
		surfaceCapabilities.minImageExtent.height,
		surfaceCapabilities.maxImageExtent.height
	);

	return actualExtent;

}

void VulkanSwapChain::createSwapChain() {

	SwapChainSupportDetails swapChainSupport = querySwapChainSupport();

	VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(swapChainSupport.formats);

	VkPresentModeKHR presentMode = chooseSwapPresentMode(swapChainSupport.presentModes);

	VkExtent2D extent = chooseSwapExtent(swapChainSupport.capabilities);


	VkSwapchainCreateInfoKHR createInfo{};

	createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
	createInfo.surface = vulkanDevice.getSurface();

	uint32_t imageCount = swapChainSupport.capabilities.minImageCount + 1;

	if (swapChainSupport.capabilities.maxImageCount > 0 &&
		imageCount > swapChainSupport.capabilities.maxImageCount) {
		imageCount = swapChainSupport.capabilities.maxImageCount;
	}

	createInfo.minImageCount = imageCount;
	createInfo.imageFormat = surfaceFormat.format;
	createInfo.imageColorSpace = surfaceFormat.colorSpace;
	createInfo.imageExtent = extent;
	createInfo.imageArrayLayers = 1;
	createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

	uint32_t queueFamilyIndices[] = {
		vulkanDevice.getQueueFamilies().graphicsFamily.value(),
		vulkanDevice.getQueueFamilies().presentFamily.value()
	};


	if (vulkanDevice.getQueueFamilies().graphicsFamily != vulkanDevice.getQueueFamilies().presentFamily) {
		createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
		createInfo.queueFamilyIndexCount = 2;
		createInfo.pQueueFamilyIndices = queueFamilyIndices;
	} else {
		createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		createInfo.queueFamilyIndexCount = 0;
		createInfo.pQueueFamilyIndices = nullptr;
	}

	createInfo.preTransform = swapChainSupport.capabilities.currentTransform;
	createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	createInfo.presentMode = presentMode;
	createInfo.clipped = VK_TRUE;
	createInfo.oldSwapchain = VK_NULL_HANDLE;

	if (vkCreateSwapchainKHR(vulkanDevice.getDevice(), &createInfo, nullptr, &swapChain) != VK_SUCCESS) {
		throw std::runtime_error("failed to create swapchain");
	}

	swapChainImageFormat = surfaceFormat.format;
	swapChainExtent = extent;

	uint32_t realImageCount = 0;
	if (vkGetSwapchainImagesKHR(vulkanDevice.getDevice(), swapChain, &realImageCount, nullptr) != VK_SUCCESS) {
		throw std::runtime_error("failed to get realImageCount");
	}

	swapChainImages.resize(realImageCount);
	if (vkGetSwapchainImagesKHR(vulkanDevice.getDevice(), swapChain, &realImageCount, swapChainImages.data()) != VK_SUCCESS) {
		throw std::runtime_error("failed to get swapChainImages");
	}

}

void VulkanSwapChain::createImageViews() {
	swapChainImageViews.resize(swapChainImages.size());

	for (size_t i = 0; i < swapChainImages.size(); i++) {
		VkImageViewCreateInfo createInfo{};
		createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		createInfo.image = swapChainImages[i];
		createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		createInfo.format = swapChainImageFormat;
		createInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
		createInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
		createInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
		createInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;

		VkImageSubresourceRange subresourceRange{};
		subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		subresourceRange.baseMipLevel = 0;
		subresourceRange.levelCount = 1;
		subresourceRange.baseArrayLayer = 0;
		subresourceRange.layerCount = 1;
		createInfo.subresourceRange = subresourceRange;

		if (vkCreateImageView(vulkanDevice.getDevice(), &createInfo, nullptr, &swapChainImageViews[i]) != VK_SUCCESS) {
			throw std::runtime_error("failed to createImageView");
		}
	}
}
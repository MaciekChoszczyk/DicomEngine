#include "VulkanImage.h"

VulkanImage::VulkanImage(VulkanDevice& device, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling,
	VkImageUsageFlags usage, VmaMemoryUsage memoryUsage, VkImageAspectFlags aspectFlags, uint32_t depth,
	bool isExportable, VmaAllocationCreateFlags vmaFlags, bool is3D)
	: vulkanDevice(device), width(width), height(height), depth(depth), format(format) {
	VkImageCreateInfo imageInfo{};
	imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	bool use3D = is3D || (depth > 1);
	imageInfo.imageType = use3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
	
	imageInfo.extent.width = width;
	imageInfo.extent.height = height;
	imageInfo.extent.depth = depth;
	imageInfo.mipLevels = 1;
	imageInfo.arrayLayers = 1;
	imageInfo.format = format;
	imageInfo.tiling = tiling;
	imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	imageInfo.usage = usage;
	imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

	VkExternalMemoryImageCreateInfo extImageInfo{};
	if (isExportable) {
		extImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
		extImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;
		imageInfo.pNext = &extImageInfo;
	}

	if (!isExportable) { // optix memory preset
		VmaAllocationCreateInfo allocCreateInfo{};
		allocCreateInfo.usage = memoryUsage;
		allocCreateInfo.flags = vmaFlags;

		if (vmaCreateImage(vulkanDevice.getAllocator(), &imageInfo, &allocCreateInfo, &image, &allocation, nullptr) != VK_SUCCESS) {
			throw std::runtime_error("Failed to create image via VMA!");
		}
	} else {
		
		if (vkCreateImage(vulkanDevice.getDevice(), &imageInfo, nullptr, &image) != VK_SUCCESS) {
			throw std::runtime_error("Failed to create exportable VkImage!");
		}

		VkMemoryRequirements memReqs;
		vkGetImageMemoryRequirements(vulkanDevice.getDevice(), image, &memReqs);
		m_allocationSize = memReqs.size;

		VkExportMemoryAllocateInfoKHR exportAllocInfo{};
		exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO_KHR;
		exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;

		VkMemoryDedicatedAllocateInfo dedicatedAllocInfo{};
		dedicatedAllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
		dedicatedAllocInfo.image = image;
		dedicatedAllocInfo.pNext = &exportAllocInfo;

		VkMemoryAllocateInfo allocInfo{};
		allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocInfo.pNext = &dedicatedAllocInfo;
		allocInfo.allocationSize = memReqs.size;
		allocInfo.memoryTypeIndex = vulkanDevice.findMemoryType(memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

		if (vkAllocateMemory(vulkanDevice.getDevice(), &allocInfo, nullptr, &m_exportableDeviceMemory) != VK_SUCCESS) {
			throw std::runtime_error("Failed to allocate exportable device memory!");
		}

		vkBindImageMemory(vulkanDevice.getDevice(), image, m_exportableDeviceMemory, 0);
	}

	createImageView(aspectFlags, use3D);
}

VulkanImage::~VulkanImage() noexcept {
	if (imageView != VK_NULL_HANDLE) {
		vkDestroyImageView(vulkanDevice.getDevice(), imageView, nullptr);
	}
	if (allocation != VK_NULL_HANDLE) {
		vmaDestroyImage(vulkanDevice.getAllocator(), image, allocation);
	} else if (image != VK_NULL_HANDLE) {
		vkDestroyImage(vulkanDevice.getDevice(), image, nullptr);
	}
	if (m_exportableDeviceMemory != VK_NULL_HANDLE) {
		vkFreeMemory(vulkanDevice.getDevice(), m_exportableDeviceMemory, nullptr);
	}
}

void VulkanImage::copyFromBuffer(VkBuffer buffer) {
	VkCommandBuffer commandBuffer = vulkanDevice.beginSingleTimeCommands();
	VkBufferImageCopy region{};
	region.bufferOffset = 0;
	region.bufferRowLength = 0;
	region.bufferImageHeight = 0;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.mipLevel = 0;
	region.imageSubresource.baseArrayLayer = 0;
	region.imageSubresource.layerCount = 1;
	region.imageOffset = { 0, 0, 0 };
	region.imageExtent = { width, height, depth };
	vkCmdCopyBufferToImage(commandBuffer, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
	vulkanDevice.endSingleTimeCommands(commandBuffer);
}

void VulkanImage::transitionLayout(VkImageLayout oldLayout, VkImageLayout newLayout) {
	VkCommandBuffer commandBuffer = vulkanDevice.beginSingleTimeCommands();

	VkImageMemoryBarrier barrier{};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = oldLayout;
	barrier.newLayout = newLayout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = 1;

	VkPipelineStageFlags sourceStage;
	VkPipelineStageFlags destinationStage;

	if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
		newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {

		barrier.srcAccessMask = 0;
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

		sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

	} else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
		newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {

		barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;

	} else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
		newLayout == VK_IMAGE_LAYOUT_GENERAL) {

		barrier.srcAccessMask = 0;
		barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

	
	} else if (oldLayout == VK_IMAGE_LAYOUT_GENERAL &&
		newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {

		barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
		destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

	
	} else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
		newLayout == VK_IMAGE_LAYOUT_GENERAL) {

		barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

	} else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
         newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {

        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else {
		throw std::invalid_argument("Unsupported layout transition!");
	}

	vkCmdPipelineBarrier(
		commandBuffer,
		sourceStage,
		destinationStage,
		0,
		0, nullptr,
		0, nullptr,
		1, &barrier
	);

	vulkanDevice.endSingleTimeCommands(commandBuffer);
	currentLayout = newLayout;
}

void VulkanImage::createImageView(VkImageAspectFlags aspectFlags, bool is3D) {
	VkImageViewCreateInfo viewInfo{};
	viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	viewInfo.image = image;
	viewInfo.viewType = is3D ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
	viewInfo.format = format;
	viewInfo.subresourceRange.aspectMask = aspectFlags;
	viewInfo.subresourceRange.baseMipLevel = 0;
	viewInfo.subresourceRange.levelCount = 1;
	viewInfo.subresourceRange.baseArrayLayer = 0;
	viewInfo.subresourceRange.layerCount = 1;
	if (vkCreateImageView(vulkanDevice.getDevice(), &viewInfo, nullptr, &imageView) != VK_SUCCESS) {
		throw std::runtime_error("Failed to create texture image view!");
	}
}

HANDLE VulkanImage::getWin32Handle() {
	if (m_win32Handle != nullptr) {
		return m_win32Handle;
	}

	VkMemoryGetWin32HandleInfoKHR getHandleInfo{};
	getHandleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
	getHandleInfo.memory = m_exportableDeviceMemory; // !!!!!! NOCOPY feature, bridge optix (cuda) <---> vulkan interop 
	getHandleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;

	auto fpGetMemoryWin32HandleKHR = (PFN_vkGetMemoryWin32HandleKHR)
		vkGetDeviceProcAddr(vulkanDevice.getDevice(), "vkGetMemoryWin32HandleKHR");

	if (!fpGetMemoryWin32HandleKHR) {
		throw std::runtime_error("no pointer to vkGetMemoryWin32HandleKHR!");
	}

	if (fpGetMemoryWin32HandleKHR(vulkanDevice.getDevice(), &getHandleInfo, &m_win32Handle) != VK_SUCCESS) {
		throw std::runtime_error("error getting HANDLE Win32!");
	}

	return m_win32Handle;
}
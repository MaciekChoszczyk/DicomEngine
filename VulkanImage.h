#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <vulkan/vulkan.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan_win32.h>

#include <vulkanDevice.h>


class VulkanImage {
public:
	VulkanImage(VulkanDevice& device, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling,
		VkImageUsageFlags usage, VmaMemoryUsage memoryUsage, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT, uint32_t depth = 1,
		bool isExportable = false, VmaAllocationCreateFlags vmaFlags = 0, bool is3D = false);
	~VulkanImage() noexcept;

	VulkanImage(const VulkanImage&) = delete;
	VulkanImage& operator=(const VulkanImage&) = delete;

	VkImage getImage() const { return image; }
	VkImageView getImageView() const { return imageView; }
	VkFormat getFormat() const { return format; }

	uint32_t getWidth() const { return width; }
	uint32_t getHeight() const { return height; }
	uint32_t getDepth() const { return depth; }
	VkDeviceSize getAllocationSize() const { return m_allocationSize; }

	void transitionLayout(VkImageLayout oldLayout, VkImageLayout newLayout);
	void copyFromBuffer(VkBuffer buffer);

	HANDLE getWin32Handle();
private:
	VulkanDevice& vulkanDevice;

	VkImage image = VK_NULL_HANDLE;
	VmaAllocation  allocation = VK_NULL_HANDLE;
	VkImageView imageView = VK_NULL_HANDLE;
	VkDeviceSize m_allocationSize = 0;

	VkFormat format;
	VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	uint32_t width;
	uint32_t height;
	uint32_t depth;

	HANDLE m_win32Handle = nullptr;
	VkDeviceMemory m_exportableDeviceMemory = VK_NULL_HANDLE;

	void createImageView(VkImageAspectFlags aspectFlags, bool is3D = false);
};
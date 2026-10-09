#pragma once

#include <VulkanDevice.h>

class VulkanBuffer {
public:

	VulkanBuffer(VulkanDevice& vulkanDevice, VkDeviceSize allocationSize, VkBufferUsageFlags usageFlags, VmaMemoryUsage memoryUsage,
		VmaAllocationCreateFlags allocationFlags = 0);
	~VulkanBuffer() noexcept;

	VulkanBuffer(const VulkanBuffer&) = delete;
	VulkanBuffer& operator=(const VulkanBuffer&) = delete;

	VkResult map(void** data);
	void unmap();
	VkResult flush(VkDeviceSize size = VK_WHOLE_SIZE, VkDeviceSize offset = 0);
	void writeToBuffer(const void* data, VkDeviceSize size = VK_WHOLE_SIZE, VkDeviceSize offset = 0);
	
	VkBuffer getBuffer() const { return buffer; }
	VkDeviceSize getBufferSize() const { return allocationSize; }
private:

	VulkanDevice& vulkanDevice;
	VmaAllocation allocation = VK_NULL_HANDLE;

	VkBuffer buffer = VK_NULL_HANDLE;
	VkDeviceSize allocationSize;
	void* mappedMemory = nullptr;
};
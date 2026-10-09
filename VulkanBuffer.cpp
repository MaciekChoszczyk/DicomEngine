#include <VulkanBuffer.h>

VulkanBuffer::VulkanBuffer(VulkanDevice& vulkanDevice, VkDeviceSize allocationSize, VkBufferUsageFlags usageFlags, VmaMemoryUsage memoryUsage,
	VmaAllocationCreateFlags allocationFlags) : vulkanDevice(vulkanDevice), allocationSize(allocationSize) {

	VkBufferCreateInfo createBufferInfo{};
	createBufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	createBufferInfo.size = allocationSize;
	createBufferInfo.usage = usageFlags;
	createBufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	//createBufferInfo.queueFamilyIndexCount
	//createBufferInfo.pQueueFamilyIndices

	VmaAllocationCreateInfo createAllocationInfo{};
	createAllocationInfo.usage = memoryUsage;
	createAllocationInfo.flags = allocationFlags;


	if (vmaCreateBuffer(vulkanDevice.getAllocator(), &createBufferInfo, &createAllocationInfo, &buffer, &allocation, nullptr) != VK_SUCCESS) {
		throw std::runtime_error("failed to create buffer vma");
	}
}


VulkanBuffer::~VulkanBuffer() {
	if (mappedMemory != nullptr) {
		unmap();
	}

	if (buffer != VK_NULL_HANDLE && allocation != VK_NULL_HANDLE) {
		vmaDestroyBuffer(vulkanDevice.getAllocator(), buffer, allocation);
	}
}

VkResult VulkanBuffer::map(void** data) {
	VkResult result = vmaMapMemory(vulkanDevice.getAllocator(), allocation, data);
		
	if (result != VK_SUCCESS) {
		return result;
	}

	mappedMemory = *data;

	return result;
}

void VulkanBuffer::unmap() {
	if (mappedMemory != nullptr) {
		vmaUnmapMemory(vulkanDevice.getAllocator(), allocation);
		mappedMemory = nullptr;
	}
}

VkResult VulkanBuffer::flush(VkDeviceSize size, VkDeviceSize offset) {
	VkResult result = vmaFlushAllocation(vulkanDevice.getAllocator(), allocation, offset, size);
	
	return result;
}

void VulkanBuffer::writeToBuffer(const void* data, VkDeviceSize size, VkDeviceSize offset) {
	if (size == VK_WHOLE_SIZE) {
		size = allocationSize;
	}

	void* memPtr = nullptr;
	if (map(&memPtr) == VK_SUCCESS) {
		char* memOffset = static_cast<char*>(memPtr) + offset;
		std::memcpy(memOffset, data, size);
		unmap();
	} else {
		throw std::runtime_error("failed to map buffer write");
	}
}

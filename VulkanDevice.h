#pragma once

#include <platform/glfw/VulkanWindow.h>
#include "openxr/OpenXRContext.h"

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

#include <iostream>
#include <stdexcept>
#include <vector>
#include <optional>
#include <set>

struct QueueFamilyIndices {
	std::optional<uint32_t> graphicsFamily;
	std::optional<uint32_t> presentFamily;

	bool isComplete() const {
		return graphicsFamily.has_value() && presentFamily.has_value();
	}
};

class VulkanDevice {
public:
	VulkanDevice(VulkanWindow& window, OpenXRContext* xrContext = nullptr);
	~VulkanDevice() noexcept;

	VulkanDevice(const VulkanDevice&) = delete;
	VulkanDevice& operator=(const VulkanDevice&) = delete;

	VkInstance getInstance() const noexcept { return instance; }
	VkSurfaceKHR getSurface() const noexcept { return surface; }
	VkPhysicalDevice getPhysicalDevice() const noexcept { return physicalDevice; }
	VkDevice getDevice() const noexcept { return device; }
	VkQueue getGraphicsQueue() const noexcept { return graphicsQueue; }
	VkQueue getPresentQueue() const noexcept { return presentQueue; }
	QueueFamilyIndices getQueueFamilies() const { return findQueueFamilies(physicalDevice); }
	VmaAllocator getAllocator() const { return allocator; }
	VkCommandBuffer beginSingleTimeCommands();
	void endSingleTimeCommands(VkCommandBuffer commandBuffer);
	VkCommandPool getCommandPool() const noexcept { return commandPool; }
	uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;

private:
	VkInstance instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
	VkSurfaceKHR surface = VK_NULL_HANDLE;
	VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
	VkDevice device = VK_NULL_HANDLE;
	VkQueue graphicsQueue = VK_NULL_HANDLE;
	VkQueue presentQueue = VK_NULL_HANDLE;
	VmaAllocator allocator{ VK_NULL_HANDLE };
	VkCommandPool commandPool = VK_NULL_HANDLE;

	OpenXRContext* xrContext = nullptr;

	void createInstance();
	void setupDebugMessenger();
	void createSurface(VulkanWindow& window);
	QueueFamilyIndices findQueueFamilies(VkPhysicalDevice physicalDevice) const;
	bool isPhysicalDeviceSuitable(VkPhysicalDevice physicalDevice) const;
	void pickPhysicalDevice();
	void createLogicalDevice();
	void createAllocator();
	void createCommandPool();
};
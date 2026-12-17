#pragma once

#define XR_USE_GRAPHICS_API_VULKAN
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <string>

class OpenXRContext {
public:
	OpenXRContext() = default;
	~OpenXRContext();

	bool IsActive() const { return instance != XR_NULL_HANDLE && systemId != XR_NULL_SYSTEM_ID; }
	bool CreateVulkanInstance(const VkInstanceCreateInfo* createInfo, VkInstance* outInstance);
	bool GetVulkanPhysicalDevice(VkInstance vkInstance, VkPhysicalDevice* outPhysicalDevice);
	bool CreateVulkanDevice(VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* createInfo, VkDevice* outDevice);


	bool Initialize(const std::string& appName = "DicomEngineVR");
	void Shutdown();

	XrInstance GetInstance() const { return instance; }
	XrSystemId GetSystemId() const { return systemId; }

private:
	bool CreateInstance(const std::string& appName);
	bool InitializeSystem();

	XrInstance instance = XR_NULL_HANDLE;
	XrSystemId systemId = XR_NULL_SYSTEM_ID;

	bool LoadVulkanFunctions();
	PFN_xrGetVulkanGraphicsRequirements2KHR pfnGetVulkanGraphicsRequirements2KHR = nullptr;
	PFN_xrCreateVulkanInstanceKHR pfnCreateVulkanInstanceKHR = nullptr;
	PFN_xrGetVulkanGraphicsDevice2KHR pfnGetVulkanGraphicsDevice2KHR = nullptr;
	PFN_xrCreateVulkanDeviceKHR pfnCreateVulkanDeviceKHR = nullptr;
};
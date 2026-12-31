#pragma once

#define XR_USE_GRAPHICS_API_VULKAN
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <string>
#include <vector>

struct XrSwapchainInfo {
	XrSwapchain handle = XR_NULL_HANDLE;
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<XrSwapchainImageVulkan2KHR> images;
};

struct XrFrameData {
	bool shouldRender = false;
	XrTime predictedDisplayTime = 0;
	std::vector<XrView> views; // [0] = left eye, [1] = right eye
};

class OpenXRContext {
public:
	OpenXRContext() = default;
	~OpenXRContext();

	bool IsActive() const { return instance != XR_NULL_HANDLE && systemId != XR_NULL_SYSTEM_ID; }
	bool CreateVulkanInstance(const VkInstanceCreateInfo* createInfo, VkInstance* outInstance);
	bool GetVulkanPhysicalDevice(VkInstance vkInstance, VkPhysicalDevice* outPhysicalDevice);
	bool CreateVulkanDevice(VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* createInfo, VkDevice* outDevice);

	bool CreateSession(VkInstance vkInstance, VkPhysicalDevice physicalDevice, VkDevice vkDevice, uint32_t queueFamilyIndex, uint32_t queueIndex = 0);
	void PollEvents();
	bool IsSessionRunning() const { return sessionRunning; }
	XrSession GetSession() const { return session; }
	XrSpace GetReferenceSpace() const { return referenceSpace; }

	bool Initialize(const std::string& appName = "DicomEngineVR");
	void Shutdown();

	XrInstance GetInstance() const { return instance; }
	XrSystemId GetSystemId() const { return systemId; }

	bool CreateSwapchains();
	bool BeginFrame(XrFrameData& outFrame);
	bool AcquireAndWaitSwapchainImage(uint32_t eyeIndex, uint32_t& outImageIndex);
	bool ReleaseSwapchainImage(uint32_t eyeIndex);
	void EndFrame(const XrFrameData& frameData);

	const std::vector<XrSwapchainInfo>& GetSwapchains() const { return swapchains; }

	const XrFrameData* GetActiveFrame() const {
		return frameActive ? &currentFrame : nullptr;
	}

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

	XrSession session = XR_NULL_HANDLE;
	XrSpace referenceSpace = XR_NULL_HANDLE;
	XrSessionState sessionState = XR_SESSION_STATE_UNKNOWN;
	bool sessionRunning = false;

	std::vector<XrViewConfigurationView> viewConfigs;
	std::vector<XrSwapchainInfo> swapchains;
	int64_t colorSwapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;

	XrFrameData currentFrame{};
	bool frameActive = false;

	PFN_xrCreatePassthroughHTC pfnCreatePassthroughHTC = nullptr;
	PFN_xrDestroyPassthroughHTC pfnDestroyPassthroughHTC = nullptr;
	XrPassthroughHTC passthroughHTC = XR_NULL_HANDLE;

	// Disabled: XR_HTC_passthrough returns XR_SUCCESS (CMD_PASSTHROUGH_SUPPORT: 1)
	// with no OpenXR validation errors, but submitting XrCompositionLayerPassthroughHTC
	// renders a black screen on VIVE Focus 3 (PCVR via VBS + SteamVR/OpenXR v2.19.7).
	// Kept behind a flag pending feedback from Khronos OpenXR Discord / HTC forums.
	bool enablePassthrough = false;
};
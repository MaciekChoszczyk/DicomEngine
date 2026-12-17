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

	bool Initialize(const std::string& appName = "DicomEngineVR");
	void Shutdown();

	XrInstance GetInstance() const { return instance; }
	XrSystemId GetSystemId() const { return systemId; }

private:
	bool CreateInstance(const std::string& appName);
	bool InitializeSystem();

	XrInstance instance = XR_NULL_HANDLE;
	XrSystemId systemId = XR_NULL_SYSTEM_ID;
};
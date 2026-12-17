#include "OpenXRContext.h"
#include <iostream>
#include <vector>
#include <cstdlib>
#include <cstring>

OpenXRContext::~OpenXRContext() {
	Shutdown();
}

void OpenXRContext::Shutdown() {
    if (instance != XR_NULL_HANDLE) {
        xrDestroyInstance(instance);
        instance = XR_NULL_HANDLE;
    }
    systemId = XR_NULL_SYSTEM_ID;
}

bool OpenXRContext::Initialize(const std::string& appName) {
    if (!CreateInstance(appName)) return false;
	if (!InitializeSystem()) return false;
    return true;
}

bool OpenXRContext::CreateInstance(const std::string& appName) {
#ifndef NDEBUG
    _putenv_s("XR_API_LAYER_PATH", "xr_layers");
#endif
    uint32_t layerCount = 0;
    xrEnumerateApiLayerProperties(0, &layerCount, nullptr);
    std::vector<XrApiLayerProperties> availableLayers(layerCount, { XR_TYPE_API_LAYER_PROPERTIES });
    xrEnumerateApiLayerProperties(layerCount, &layerCount, availableLayers.data());

    std::vector<const char*> enabledLayers;
#ifndef NDEBUG
    const char* validationLayer = "XR_APILAYER_LUNARG_core_validation";
    for (const auto& layer : availableLayers) {
        if (std::strcmp(layer.layerName, validationLayer) == 0) {
            enabledLayers.push_back(validationLayer);
            std::cout << "[OpenXR] Validation layer enabled: " << validationLayer << "\n";
            break;
        }
    }
#endif
    std::vector<const char*> enabledExtensions = {
        XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME
    };

    XrInstanceCreateInfo createInfo{ XR_TYPE_INSTANCE_CREATE_INFO };
    std::strncpy(createInfo.applicationInfo.applicationName, appName.c_str(), XR_MAX_APPLICATION_NAME_SIZE - 1);
    createInfo.applicationInfo.applicationVersion = 1;
    std::strncpy(createInfo.applicationInfo.engineName, "DicomEngine", XR_MAX_ENGINE_NAME_SIZE - 1);
    createInfo.applicationInfo.engineVersion = 1;
    createInfo.applicationInfo.apiVersion = XR_API_VERSION_1_0;

    createInfo.enabledApiLayerCount = static_cast<uint32_t>(enabledLayers.size());
    createInfo.enabledApiLayerNames = enabledLayers.empty() ? nullptr : enabledLayers.data();
    createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    createInfo.enabledExtensionNames = enabledExtensions.data();

    XrResult res = xrCreateInstance(&createInfo, &instance);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrCreateInstance failed! Code: " << res << "\n";
        return false;
    }


    XrInstanceProperties instanceProps{ XR_TYPE_INSTANCE_PROPERTIES };
    xrGetInstanceProperties(instance, &instanceProps);
    std::cout << "[OpenXR] Runtime: " << instanceProps.runtimeName
        << " v" << XR_VERSION_MAJOR(instanceProps.runtimeVersion) << "."
        << XR_VERSION_MINOR(instanceProps.runtimeVersion) << "."
        << XR_VERSION_PATCH(instanceProps.runtimeVersion) << "\n";

    return true;
}

bool OpenXRContext::InitializeSystem() {
	return true;
}
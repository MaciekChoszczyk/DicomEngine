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
    pfnGetVulkanGraphicsRequirements2KHR = nullptr;
    pfnCreateVulkanInstanceKHR = nullptr;
    pfnGetVulkanGraphicsDevice2KHR = nullptr;
    pfnCreateVulkanDeviceKHR = nullptr;
}

bool OpenXRContext::Initialize(const std::string& appName) {
    if (!CreateInstance(appName)) return false;
    if (!InitializeSystem()) return false;
    if (!LoadVulkanFunctions()) return false;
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
    XrSystemGetInfo systemInfo{ XR_TYPE_SYSTEM_GET_INFO };
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;

    XrResult res = xrGetSystem(instance, &systemInfo, &systemId);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrGetSystem failed! Code: " << res << "\n";
        if (res == XR_ERROR_FORM_FACTOR_UNAVAILABLE) {
            std::cerr << "[OpenXR] No HMD detected (connect a headset or enable the null driver in SteamVR).\n";
        }
        return false;
    }

    XrSystemProperties systemProps{ XR_TYPE_SYSTEM_PROPERTIES };
    res = xrGetSystemProperties(instance, systemId, &systemProps);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrGetSystemProperties failed! Code: " << res << "\n";
        return false;
    }

    std::cout << "[OpenXR] System: " << systemProps.systemName << "\n"
        << "  Max resolution: " << systemProps.graphicsProperties.maxSwapchainImageWidth
        << "x" << systemProps.graphicsProperties.maxSwapchainImageHeight << "\n"
        << "  Position tracking: " << (systemProps.trackingProperties.positionTracking ? "yes" : "no") << "\n"
        << "  Orientation tracking: " << (systemProps.trackingProperties.orientationTracking ? "yes" : "no") << "\n";

    return true;
}

bool OpenXRContext::LoadVulkanFunctions() {
    auto loadFn = [&](const char* name, PFN_xrVoidFunction* fn) {
        XrResult res = xrGetInstanceProcAddr(instance, name, fn);
        if (XR_FAILED(res) || *fn == nullptr) {
            std::cerr << "[OpenXR] Failed to load function: " << name << " (code: " << res << ")\n";
            return false;
        }
        return true;
        };

    if (!loadFn("xrGetVulkanGraphicsRequirements2KHR", reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetVulkanGraphicsRequirements2KHR)) ||
        !loadFn("xrCreateVulkanInstanceKHR", reinterpret_cast<PFN_xrVoidFunction*>(&pfnCreateVulkanInstanceKHR)) ||
        !loadFn("xrGetVulkanGraphicsDevice2KHR", reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetVulkanGraphicsDevice2KHR)) ||
        !loadFn("xrCreateVulkanDeviceKHR", reinterpret_cast<PFN_xrVoidFunction*>(&pfnCreateVulkanDeviceKHR))) {
        return false;
    }

    // Required by the OpenXR spec before creating a Vulkan session
    XrGraphicsRequirementsVulkan2KHR requirements{ XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR };
    XrResult res = pfnGetVulkanGraphicsRequirements2KHR(instance, systemId, &requirements);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrGetVulkanGraphicsRequirements2KHR failed! Code: " << res << "\n";
        return false;
    }

    std::cout << "[OpenXR] Vulkan API supported: "
        << XR_VERSION_MAJOR(requirements.minApiVersionSupported) << "."
        << XR_VERSION_MINOR(requirements.minApiVersionSupported) << " - "
        << XR_VERSION_MAJOR(requirements.maxApiVersionSupported) << "."
        << XR_VERSION_MINOR(requirements.maxApiVersionSupported) << "\n";

    return true;
}

bool OpenXRContext::CreateVulkanInstance(const VkInstanceCreateInfo* createInfo, VkInstance* outInstance) {
    XrVulkanInstanceCreateInfoKHR xrCreateInfo{ XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR };
    xrCreateInfo.systemId = systemId;
    xrCreateInfo.createFlags = 0;
    xrCreateInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrCreateInfo.vulkanCreateInfo = createInfo;
    xrCreateInfo.vulkanAllocator = nullptr;

    VkResult vkResult = VK_SUCCESS;
    XrResult res = pfnCreateVulkanInstanceKHR(instance, &xrCreateInfo, outInstance, &vkResult);
    if (XR_FAILED(res) || vkResult != VK_SUCCESS) {
        std::cerr << "[OpenXR] xrCreateVulkanInstanceKHR failed! XrResult: " << res << ", VkResult: " << vkResult << "\n";
        return false;
    }
    return true;
}

bool OpenXRContext::GetVulkanPhysicalDevice(VkInstance vkInstance, VkPhysicalDevice* outPhysicalDevice) {
    XrVulkanGraphicsDeviceGetInfoKHR deviceGetInfo{ XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR };
    deviceGetInfo.systemId = systemId;
    deviceGetInfo.vulkanInstance = vkInstance;

    XrResult res = pfnGetVulkanGraphicsDevice2KHR(instance, &deviceGetInfo, outPhysicalDevice);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrGetVulkanGraphicsDevice2KHR failed! Code: " << res << "\n";
        return false;
    }
    return true;
}

bool OpenXRContext::CreateVulkanDevice(VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* createInfo, VkDevice* outDevice) {
    XrVulkanDeviceCreateInfoKHR xrDeviceInfo{ XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR };
    xrDeviceInfo.systemId = systemId;
    xrDeviceInfo.createFlags = 0;
    xrDeviceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrDeviceInfo.vulkanPhysicalDevice = physicalDevice;
    xrDeviceInfo.vulkanCreateInfo = createInfo;
    xrDeviceInfo.vulkanAllocator = nullptr;

    VkResult vkResult = VK_SUCCESS;
    XrResult res = pfnCreateVulkanDeviceKHR(instance, &xrDeviceInfo, outDevice, &vkResult);
    if (XR_FAILED(res) || vkResult != VK_SUCCESS) {
        std::cerr << "[OpenXR] xrCreateVulkanDeviceKHR failed! XrResult: " << res << ", VkResult: " << vkResult << "\n";
        return false;
    }
    return true;
}
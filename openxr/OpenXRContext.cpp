#include "OpenXRContext.h"
#include <iostream>
#include <vector>
#include <cstdlib>
#include <cstring>

OpenXRContext::~OpenXRContext() {
	Shutdown();
}

void OpenXRContext::Shutdown() {

    for (auto& sc : swapchains) {
        if (sc.handle != XR_NULL_HANDLE) {
            xrDestroySwapchain(sc.handle);
        }
    }
    swapchains.clear();
    viewConfigs.clear();

    if (referenceSpace != XR_NULL_HANDLE) {
        xrDestroySpace(referenceSpace);
        referenceSpace = XR_NULL_HANDLE;
    }

    if (passthroughHTC != XR_NULL_HANDLE && pfnDestroyPassthroughHTC) {
        pfnDestroyPassthroughHTC(passthroughHTC);
        passthroughHTC = XR_NULL_HANDLE;
    }

    if (session != XR_NULL_HANDLE) {
        xrDestroySession(session);
        session = XR_NULL_HANDLE;
    }
    if (instance != XR_NULL_HANDLE) {
        xrDestroyInstance(instance);
        instance = XR_NULL_HANDLE;
    }
    systemId = XR_NULL_SYSTEM_ID;
    sessionState = XR_SESSION_STATE_UNKNOWN;
    sessionRunning = false;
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
        XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME,
        "XR_HTC_passthrough",
        "XR_HTC_vive_focus3_controller_interaction"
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

    uint32_t extCount = 0;
    xrEnumerateInstanceExtensionProperties(nullptr, 0, &extCount, nullptr);
    std::vector<XrExtensionProperties> availableExts(extCount, { XR_TYPE_EXTENSION_PROPERTIES });
    xrEnumerateInstanceExtensionProperties(nullptr, extCount, &extCount, availableExts.data());

    std::cout << "[OpenXR] Extensions containing passthrough/blend/htc/fb:\n";
    for (const auto& ext : availableExts) {
        std::string name = ext.extensionName;
        if (name.find("passthrough") != std::string::npos ||
            name.find("PASSTHROUGH") != std::string::npos ||
            name.find("HTC") != std::string::npos ||
            name.find("FB_") != std::string::npos) {
            std::cout << "  - " << name << "\n";
        }
    }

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

    uint32_t blendCount = 0;
    xrEnumerateEnvironmentBlendModes(
        instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &blendCount, nullptr);
    std::vector<XrEnvironmentBlendMode> blendModes(blendCount);
    xrEnumerateEnvironmentBlendModes(
        instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, blendCount, &blendCount, blendModes.data());

    std::cout << "[OpenXR] Supported blend modes:\n";
    for (auto mode : blendModes) {
        std::cout << "  - " << mode << " (1=OPAQUE, 2=ADDITIVE, 3=ALPHA_BLEND)\n";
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

bool OpenXRContext::CreateSession(VkInstance vkInstance, VkPhysicalDevice physicalDevice, VkDevice vkDevice, uint32_t queueFamilyIndex, uint32_t queueIndex) {
    XrGraphicsBindingVulkan2KHR graphicsBinding{ XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR };
    graphicsBinding.instance = vkInstance;
    graphicsBinding.physicalDevice = physicalDevice;
    graphicsBinding.device = vkDevice;
    graphicsBinding.queueFamilyIndex = queueFamilyIndex;
    graphicsBinding.queueIndex = queueIndex;

    XrSessionCreateInfo sessionInfo{ XR_TYPE_SESSION_CREATE_INFO };
    sessionInfo.next = &graphicsBinding;
    sessionInfo.systemId = systemId;

    XrResult res = xrCreateSession(instance, &sessionInfo, &session);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrCreateSession failed! Code: " << res << "\n";
        return false;
    }

    // Create a LOCAL reference space centered where the user starts the app
    XrReferenceSpaceCreateInfo spaceInfo{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation = { 0.0f, 0.0f, 0.0f, 1.0f };
    spaceInfo.poseInReferenceSpace.position = { 0.0f, 0.0f, 0.0f };

    res = xrCreateReferenceSpace(session, &spaceInfo, &referenceSpace);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] xrCreateReferenceSpace failed! Code: " << res << "\n";
        return false;
    }

    xrGetInstanceProcAddr(instance, "xrCreatePassthroughHTC", reinterpret_cast<PFN_xrVoidFunction*>(&pfnCreatePassthroughHTC));
    xrGetInstanceProcAddr(instance, "xrDestroyPassthroughHTC", reinterpret_cast<PFN_xrVoidFunction*>(&pfnDestroyPassthroughHTC));

    std::cout << "[OpenXR] Session and LOCAL reference space created.\n";
    return true;
}

void OpenXRContext::PollEvents() {
    if (instance == XR_NULL_HANDLE) return;

    XrEventDataBuffer eventBuffer{ XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(instance, &eventBuffer) == XR_SUCCESS) {
        if (eventBuffer.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            auto* stateEvent = reinterpret_cast<XrEventDataSessionStateChanged*>(&eventBuffer);
            sessionState = stateEvent->state;

            std::cout << "[OpenXR] Session state -> " << sessionState << "\n";

            if (sessionState == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo beginInfo{ XR_TYPE_SESSION_BEGIN_INFO };
                beginInfo.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                if (XR_SUCCEEDED(xrBeginSession(session, &beginInfo))) {
                    sessionRunning = true;
                    std::cout << "[OpenXR] Session started (READY -> RUNNING).\n";

                    std::cout << "[OpenXR] DEBUG pfnCreatePassthroughHTC=" << (pfnCreatePassthroughHTC ? "OK" : "NULL")
                        << " handle=" << passthroughHTC << "\n";

                    if (enablePassthrough && passthroughHTC == XR_NULL_HANDLE && pfnCreatePassthroughHTC) {
                        XrPassthroughCreateInfoHTC ptInfo{ XR_TYPE_PASSTHROUGH_CREATE_INFO_HTC };
                        ptInfo.form = XR_PASSTHROUGH_FORM_PLANAR_HTC;
                        XrResult ptRes = pfnCreatePassthroughHTC(session, &ptInfo, &passthroughHTC);
                        std::cout << "[OpenXR] xrCreatePassthroughHTC (after BeginSession) result: " << ptRes << "\n";
                    }
                } else {
                    std::cerr << "[OpenXR] xrBeginSession failed!\n";
                }
            } else if (sessionState == XR_SESSION_STATE_STOPPING) {
                xrEndSession(session);
                sessionRunning = false;
                std::cout << "[OpenXR] Session stopped.\n";
            }
        }
        eventBuffer = { XR_TYPE_EVENT_DATA_BUFFER };
    }
}

bool OpenXRContext::CreateSwapchains() {
    if (session == XR_NULL_HANDLE) return false;

    // 1. Query recommended resolution for left and right eye
    uint32_t viewCount = 0;
    XrResult res = xrEnumerateViewConfigurationViews(
        instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr);
    if (XR_FAILED(res) || viewCount == 0) {
        std::cerr << "[OpenXR] xrEnumerateViewConfigurationViews failed! Code: " << res << "\n";
        return false;
    }

    viewConfigs.assign(viewCount, { XR_TYPE_VIEW_CONFIGURATION_VIEW });
    res = xrEnumerateViewConfigurationViews(
        instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, viewCount, &viewCount, viewConfigs.data());
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXR] Failed to get view configs! Code: " << res << "\n";
        return false;
    }

    // 2. Pick a Vulkan format supported by the runtime
    uint32_t formatCount = 0;
    xrEnumerateSwapchainFormats(session, 0, &formatCount, nullptr);
    std::vector<int64_t> supportedFormats(formatCount);
    xrEnumerateSwapchainFormats(session, formatCount, &formatCount, supportedFormats.data());

    colorSwapchainFormat = supportedFormats.empty() ? VK_FORMAT_B8G8R8A8_UNORM : supportedFormats[0];
    const int64_t preferredFormats[] = {
        VK_FORMAT_B8G8R8A8_SRGB,
        VK_FORMAT_R8G8B8A8_SRGB,
        VK_FORMAT_B8G8R8A8_UNORM,
        VK_FORMAT_R8G8B8A8_UNORM
    };
    bool foundPreferred = false;
    for (int64_t pref : preferredFormats) {
        for (int64_t sup : supportedFormats) {
            if (sup == pref) {
                colorSwapchainFormat = pref;
                foundPreferred = true;
                break;
            }
        }
        if (foundPreferred) break;
    }

    // 3. Create one swapchain per eye
    swapchains.resize(viewCount);
    for (uint32_t i = 0; i < viewCount; i++) {
        XrSwapchainCreateInfo createInfo{ XR_TYPE_SWAPCHAIN_CREATE_INFO };
        createInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        createInfo.format = colorSwapchainFormat;
        createInfo.sampleCount = viewConfigs[i].recommendedSwapchainSampleCount;
        createInfo.width = viewConfigs[i].recommendedImageRectWidth;
        createInfo.height = viewConfigs[i].recommendedImageRectHeight;
        createInfo.faceCount = 1;
        createInfo.arraySize = 1;
        createInfo.mipCount = 1;

        XrSwapchainInfo& sc = swapchains[i];
        sc.width = createInfo.width;
        sc.height = createInfo.height;

        res = xrCreateSwapchain(session, &createInfo, &sc.handle);
        if (XR_FAILED(res)) {
            std::cerr << "[OpenXR] xrCreateSwapchain failed for eye " << i << "! Code: " << res << "\n";
            return false;
        }

        uint32_t imageCount = 0;
        xrEnumerateSwapchainImages(sc.handle, 0, &imageCount, nullptr);
        sc.images.assign(imageCount, { XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR });
        xrEnumerateSwapchainImages(
            sc.handle,
            imageCount,
            &imageCount,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(sc.images.data())
        );

        std::cout << "[OpenXR] Swapchain eye " << i << ": "
            << sc.width << "x" << sc.height
            << " (" << imageCount << " images, VkFormat " << colorSwapchainFormat << ")\n";
    }

    return true;
}

bool OpenXRContext::BeginFrame(XrFrameData& outFrame) {

    frameActive = false;

    outFrame = {};
    if (!sessionRunning) return false;

    XrFrameWaitInfo waitInfo{ XR_TYPE_FRAME_WAIT_INFO };
    XrFrameState frameState{ XR_TYPE_FRAME_STATE };
    if (XR_FAILED(xrWaitFrame(session, &waitInfo, &frameState))) {
        return false;
    }

    XrFrameBeginInfo beginInfo{ XR_TYPE_FRAME_BEGIN_INFO };
    if (XR_FAILED(xrBeginFrame(session, &beginInfo))) {
        return false;
    }

    outFrame.predictedDisplayTime = frameState.predictedDisplayTime;

    outFrame.shouldRender = (frameState.shouldRender == XR_TRUE);
	//outFrame.shouldRender = true; // temp override for debugging


    if (outFrame.shouldRender) {
        uint32_t viewCount = static_cast<uint32_t>(swapchains.size());
        outFrame.views.assign(viewCount, { XR_TYPE_VIEW });

        XrViewLocateInfo locateInfo{ XR_TYPE_VIEW_LOCATE_INFO };
        locateInfo.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locateInfo.displayTime = frameState.predictedDisplayTime;
        locateInfo.space = referenceSpace;

        XrViewState viewState{ XR_TYPE_VIEW_STATE };
        XrResult res = xrLocateViews(
            session, &locateInfo, &viewState, viewCount, &viewCount, outFrame.views.data()
        );

        if (XR_FAILED(res) ||
            !(viewState.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) ||
            !(viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
            outFrame.shouldRender = false;
        }
    }

    currentFrame = outFrame;
    frameActive = true;

    return true;
}

bool OpenXRContext::AcquireAndWaitSwapchainImage(uint32_t eyeIndex, uint32_t& outImageIndex) {
    if (eyeIndex >= swapchains.size()) return false;

    XrSwapchainImageAcquireInfo acquireInfo{ XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (XR_FAILED(xrAcquireSwapchainImage(swapchains[eyeIndex].handle, &acquireInfo, &outImageIndex))) {
        return false;
    }

    XrSwapchainImageWaitInfo waitInfo{ XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    waitInfo.timeout = XR_INFINITE_DURATION;
    if (XR_FAILED(xrWaitSwapchainImage(swapchains[eyeIndex].handle, &waitInfo))) {
        return false;
    }

    return true;
}

bool OpenXRContext::ReleaseSwapchainImage(uint32_t eyeIndex) {
    if (eyeIndex >= swapchains.size()) return false;

    XrSwapchainImageReleaseInfo releaseInfo{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    return XR_SUCCEEDED(xrReleaseSwapchainImage(swapchains[eyeIndex].handle, &releaseInfo));
}

void OpenXRContext::EndFrame(const XrFrameData& frameData) {
    frameActive = false;
    if (!sessionRunning) return;

    std::vector<XrCompositionLayerProjectionView> projectionViews;
    XrCompositionLayerProjection layer{ XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    XrCompositionLayerPassthroughHTC ptLayer{ XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_HTC };
    std::vector<const XrCompositionLayerBaseHeader*> layers;

    XrFrameEndInfo endInfo{ XR_TYPE_FRAME_END_INFO };
    endInfo.displayTime = frameData.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

    
    if (enablePassthrough && passthroughHTC != XR_NULL_HANDLE) {
        ptLayer.space = referenceSpace;
        ptLayer.passthrough = passthroughHTC;
        ptLayer.layerFlags = 0;
        ptLayer.color.type = XR_TYPE_PASSTHROUGH_COLOR_HTC;
        ptLayer.color.next = nullptr;
        ptLayer.color.alpha = 1.0f;
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&ptLayer));
    }

   
    if (frameData.shouldRender && frameData.views.size() == swapchains.size()) {
        projectionViews.resize(swapchains.size());
        for (size_t i = 0; i < swapchains.size(); i++) {
            projectionViews[i] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
            projectionViews[i].pose = frameData.views[i].pose;
            projectionViews[i].fov = frameData.views[i].fov;
            projectionViews[i].subImage.swapchain = swapchains[i].handle;
            projectionViews[i].subImage.imageRect.offset = { 0, 0 };
            projectionViews[i].subImage.imageRect.extent = {
                static_cast<int32_t>(swapchains[i].width),
                static_cast<int32_t>(swapchains[i].height)
            };
        }

        layer.layerFlags = enablePassthrough
            ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT
            : 0;
        layer.space = referenceSpace;
        layer.viewCount = static_cast<uint32_t>(projectionViews.size());
        layer.views = projectionViews.data();

        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer));
    }

    endInfo.layerCount = static_cast<uint32_t>(layers.size());
    endInfo.layers = layers.empty() ? nullptr : layers.data();

    XrResult endRes = xrEndFrame(session, &endInfo);
    if (XR_FAILED(endRes)) {
        std::cerr << "[OpenXR] xrEndFrame failed! Code: " << endRes << "\n";
    }
}
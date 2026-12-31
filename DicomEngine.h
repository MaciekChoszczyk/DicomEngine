#pragma once

#include "VulkanTypes.h"
#include "VulkanUI.h"
#include "platform/glfw/VulkanWindow.h"
#include "openxr/OpenXRContext.h"
#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanRenderPass.h"
#include "VulkanFramebuffers.h"
#include "VulkanRenderer.h"
#include "VulkanImage.h"
#include "platform/glfw/GlfwInput.h"
#include "input/InputSnapshot.h"
#include "input/InputHandler.h"
#include "Camera.h"
#include "TransferFunction.h"
#include "VolumeScene.h"

#include "vulkanPipelines/MipPipeline.h"
#include "vulkanPipelines/DvrPipeline.h"
#include "vulkanPipelines/PathTraceRawPipeline.h"
#include "cudaPipelines/CudaMipPipeline.h"
#include "cuda/CudaResources.h"
#include "cudaPipelines/CudaDvrPipeline.h"
#include "cudaPipelines/CudaPathTracingPipeline.h"

#include "openxr/OpenXRInput.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vulkan/vulkan.h>

#include <memory>
#include <vector>
#include <optional>
#include <future>
#include <array>

struct FrameBegin {
	bool            valid = false;
	VkCommandBuffer cmd = VK_NULL_HANDLE;
	bool            xrFrameActive = false;
	XrFrameData     xrFrame{};
};

struct ViewParams {
	glm::mat4 proj{ 1.0f };
	glm::mat4 view{ 1.0f };
};

struct FrameContext {
	float      time = 0.0f;
	float      deltaTime = 0.0f;
	bool       isCameraMoving = false;
	bool       isCudaMode = false;
	VkExtent2D renderExtent{ 0, 0 };

	uint32_t   viewCount = 1; // 1 = desktop/headless, 2 = stereo VR
	ViewParams views[2]{};
};

struct FrameOutputs {
	VkImage  desktopImage = VK_NULL_HANDLE;
	bool     xrAcquiredEye[2]{ false, false };
};


class DicomEngine {
public:
	explicit DicomEngine(const std::optional<std::filesystem::path>& initialVolumePath = std::nullopt, bool enableVR = true);
	~DicomEngine() noexcept;

	DicomEngine(const DicomEngine&) = delete;
	DicomEngine& operator=(const DicomEngine&) = delete;

	void run();
	bool loadVolume(const std::filesystem::path& path);

private:
	OpenXRContext xrContext;
	VulkanWindow vulkanWindow;
	VulkanDevice vulkanDevice;
	std::unique_ptr<VulkanSwapChain> vulkanSwapChain;
	std::unique_ptr<VulkanRenderPass> vulkanRenderPass;
	std::unique_ptr<VulkanFramebuffers> vulkanFramebuffers;
	std::unique_ptr<VulkanRenderer> vulkanRenderer;

	std::unique_ptr<VolumeScene> activeVolume;

	WindowingPushConstant pushConstants{};

	GlfwInput glfwInput;
	InputHandler inputHandler;

	std::unique_ptr<Camera> camera;

	uint32_t frameIndex = 0;
	glm::mat4 prevViewMatrix{ 1.0f };

	std::unique_ptr<TransferFunction> transferFunction;
	std::unique_ptr<VulkanUI> vulkanUI;

	std::array<std::unique_ptr<VulkanImage>, 2> cudaOutputImage;
	VkExtent2D cudaExtent{ 0, 0 };
	glm::mat4 volumeModelMatrix =glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -0.55f)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.30f));


	std::unique_ptr<CudaResources> cudaResources;
	std::unique_ptr<CudaMipPipeline> cudaMipPipeline;

	std::unique_ptr<CudaDvrPipeline> cudaDvrPipeline;
	std::unique_ptr<CudaPathTracingPipeline> cudaPathTracingPipeline;


	std::vector<std::unique_ptr<IVolumePipeline>> volumePipelines;
	RenderMode currentRenderMode = RenderMode::Dvr;

	void initVulkanPipelines();
	void initCudaInterop();

	std::future<std::optional<VolumeScene::PreparedData>> pendingVolumeLoad;

	void startAsyncVolumeLoad(const std::filesystem::path& path);
	void finalizeVolumeLoad(const std::optional<VolumeScene::PreparedData>& prepared);

	VkImage renderView(VkCommandBuffer commandBuffer, const glm::mat4& proj, const glm::mat4& view, const FrameState& frame, VkExtent2D extent, uint32_t eyeIndex = 0);
	void renderUI(VkCommandBuffer commandBuffer);
	void insertViewBarrier(VkCommandBuffer commandBuffer);

	OpenXRInput xrInput;

	bool isGrabbing = false;
	glm::mat4 grabOffset{ 1.0f };

	bool isTwoHandScaling = false;
	float initialHandDistance = 0.0f;
	glm::mat4 initialModelMatrix{ 1.0f };
	glm::vec3 initialScaleCenter{ 0.0f };

	bool volumePositioned = false;
	bool prevRightStickClick = false;

	FrameBegin beginFrame();
	InputSnapshot captureInput();
	FrameContext buildFrameContext(const FrameBegin& frameBegin, const InputSnapshot& snap);
	FrameOutputs renderViews(const FrameBegin& frameBegin, const FrameContext& ctx);
	void presentAndSubmit(const FrameBegin& frameBegin, const FrameContext& ctx, const FrameOutputs& out);
};
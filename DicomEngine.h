#pragma once

#include "VulkanTypes.h"
#include "VulkanUI.h"
#include "VulkanWindow.h"
#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanRenderPass.h"
#include "VulkanFramebuffers.h"
#include "VulkanRenderer.h"
#include "VulkanImage.h"
#include "InputManager.h"
#include "Camera.h"
#include "VolumeTexture3D.h"
#include "TransferFunction.h"

#include "vulkanPipelines/MipPipeline.h"
#include "vulkanPipelines/DvrPipeline.h"
#include "vulkanPipelines/PathTraceRawPipeline.h"
#include "cudaPipelines/CudaMipPipeline.h"
#include "cuda/CudaResources.h"
#include "cudaPipelines/CudaPathTracingPipeline.h"

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include <memory>
#include <vector>

enum class RenderMode {
	Mip = 0,
	Dvr = 1,
	PathTrace = 2,
	CudaMip = 3,
	CudaPathTrace = 4,
	Count = 5,
};

class DicomEngine {
public:
	DicomEngine();
	~DicomEngine() noexcept;

	DicomEngine(const DicomEngine&) = delete;
	DicomEngine& operator=(const DicomEngine&) = delete;

	void run();

private:

	VulkanWindow vulkanWindow;
	VulkanDevice vulkanDevice;
	std::unique_ptr<VulkanSwapChain> vulkanSwapChain;
	std::unique_ptr<VulkanRenderPass> vulkanRenderPass;
	std::unique_ptr<VulkanFramebuffers> vulkanFramebuffers;
	std::unique_ptr<VulkanRenderer> vulkanRenderer;

	std::unique_ptr<VolumeTexture3D> volumeTexture;

	WindowingPushConstant pushConstants{};

	InputManager inputManager;
	std::unique_ptr<Camera> camera;

	uint32_t frameIndex = 0;
	glm::mat4 prevViewMatrix{ 1.0f };

	float deltaTime = 0.0f;
	float lastFrame = 0.0f;

	std::unique_ptr<TransferFunction> transferFunction;
	std::unique_ptr<VulkanUI> vulkanUI;

	std::unique_ptr<VulkanImage> cudaOutputImage;
	std::unique_ptr<CudaResources> cudaResources;
	std::unique_ptr<CudaMipPipeline> cudaMipPipeline;

	std::unique_ptr<CudaPathTracingPipeline> cudaPathTracingPipeline;

	std::vector<std::unique_ptr<IVolumePipeline>> volumePipelines;
	RenderMode currentRenderMode = RenderMode::Dvr;

	std::vector<float> volumeHistogram;

};
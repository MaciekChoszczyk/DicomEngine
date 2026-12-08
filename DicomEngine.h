#pragma once

#include "VulkanTypes.h"
#include "VulkanUI.h"
#include "VulkanWindow.h"
#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanRenderPass.h"
#include "VulkanFramebuffers.h"
#include "VulkanRenderer.h"
#include "VulkanBuffer.h"
#include "VulkanImage.h"
#include "InputManager.h"
#include "Camera.h"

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
	
	std::unique_ptr<VulkanImage> dicomImage;
	VkSampler dicomTextureSampler = VK_NULL_HANDLE;

	std::unique_ptr<VulkanImage> tfImage;
	VkSampler tfTextureSampler = VK_NULL_HANDLE;
	std::unique_ptr<VulkanBuffer> stagingBufferTF;

	WindowingPushConstant pushConstants{};

	InputManager inputManager;
	std::unique_ptr<Camera> camera;

	uint32_t frameIndex = 0;
	glm::mat4 prevViewMatrix{ 1.0f };

	float deltaTime = 0.0f;
	float lastFrame = 0.0f;

	std::unique_ptr<VulkanUI> vulkanUI;

	std::unique_ptr<VulkanImage> cudaOutputImage;
	std::unique_ptr<CudaResources> cudaResources;
	std::unique_ptr<CudaMipPipeline> cudaMipPipeline;

	std::unique_ptr<CudaPathTracingPipeline> cudaPathTracingPipeline;

	void createDicomVolumeTextureImage();
	void createDicomVolumeTextureSampler();

	void createTransferFunctionTextureImage();
	void createTransferFunctionTextureSampler();

	void updateTransferFunctionTexture(const std::vector<TFControlPoint>& tfPoints);
	std::vector<uint8_t> generateTransferFunctionDataFromPoints(const std::vector<TFControlPoint>& tfPoints);

	std::vector<std::unique_ptr<IVolumePipeline>> volumePipelines;
	RenderMode currentRenderMode = RenderMode::Dvr;

	std::vector<float> volumeHistogram;

	std::vector<TFControlPoint> tfPoints = {
		{ 0.0f,  0.0f, glm::vec3(0.0f, 0.0f, 0.0f) },          
		{ 0.35f, 0.0f, glm::vec3(0.6f, 0.2f, 0.15f) },       
		{ 0.55f, 0.8f, glm::vec3(0.9f, 0.1f, 0.1f) },         
		{ 0.85f, 1.0f, glm::vec3(0.95f, 0.95f, 0.85f) },      
		{ 1.0f,  1.0f, glm::vec3(1.0f, 1.0f, 1.0f) }         
	};

};
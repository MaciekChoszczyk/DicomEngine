#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "VulkanTypes.h"

#include <VulkanUI.h>
#include <memory>
#include <VulkanWindow.h>
#include <vulkan/vulkan.h>
#include <VulkanDevice.h>
#include <VulkanSwapChain.h>
#include <VulkanRenderPass.h>
#include <VulkanFramebuffers.h>
#include <VulkanPipeline.h>
#include <VulkanRenderer.h>
#include <VulkanBuffer.h>
#include "VulkanImage.h"
#include <InputManager.h>
#include <Camera.h>
#include <VulkanComputePipeline.h>
#include <denoiser/OptixDenoiserWrapper.h>

#include <DicomLoader.h>

#include <pipelines/MipPipeline.h>
#include <pipelines/DvrPipeline.h>
#include <pipelines/PathTraceRawPipeline.h>

#include <vector>

enum class RenderMode {
	Mip = 0,
	Dvr = 1,
	PathTrace = 2,
	Count = 3,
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
	//std::unique_ptr<VulkanPipeline> vulkanPipeline;
	std::unique_ptr<VulkanRenderer> vulkanRenderer;
	//std::unique_ptr<VulkanBuffer> vertexBuffer;
	//std::unique_ptr<VulkanBuffer> indexBuffer;
	
	std::unique_ptr<VulkanImage> dicomImage;
	VkSampler textureSampler = VK_NULL_HANDLE;
	VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
	//VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

	VkDescriptorSetLayout computeDescriptorSetLayout = VK_NULL_HANDLE;
	VkDescriptorSet computeDescriptorSet = VK_NULL_HANDLE;
	
	WindowingPushConstant pushConstants{};

	InputManager inputManager;
	std::unique_ptr<Camera> camera;

	std::unique_ptr<VulkanImage> computeOutputImage;
	std::unique_ptr<VulkanComputePipeline> vulkanComputePipeline;

	std::unique_ptr<VulkanImage> accumulationImage;
	uint32_t frameIndex = 0;
	glm::mat4 prevViewMatrix{ 1.0f };



	float deltaTime = 0.0f;
	float lastFrame = 0.0f;

	std::unique_ptr<VulkanUI> vulkanUI;

	OptixDenoiserWrapper denoiser;
	cudaExternalMemory_t cudaExtMemInput = nullptr;
	CUdeviceptr d_denoiserInput = 0;
	CUdeviceptr d_denoiserOutput = 0;
	CUdeviceptr d_denoiserPrevOutput = 0;

	std::unique_ptr<VulkanImage> normalImage;
	CUdeviceptr d_denoiserNormal = 0;
	cudaExternalMemory_t cudaExtMemNormal = nullptr;

	std::unique_ptr<VulkanImage> flowImage;
	CUdeviceptr d_denoiserFlow = 0;
	cudaExternalMemory_t cudaExtMemFlow = nullptr;
	glm::mat4 prevViewProjMatrix{ 1.0f }; 

	//void createVertexBuffers();
	//void createIndexBuffers();

	void createTextureImage();
	void createTextureSampler();
	void createDescriptorPool();
	//void createDescriptorSets();

	void createComputeDescriptorSetLayout();
	void createComputeDescriptorSets();

	std::vector<std::unique_ptr<IVolumePipeline>> volumePipelines;
	RenderMode currentRenderMode = RenderMode::PathTrace;
};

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

#include <vulkanPipelines/MipPipeline.h>
#include <vulkanPipelines/DvrPipeline.h>
#include <vulkanPipelines/PathTraceRawPipeline.h>

#include <cudaPipelines/CudaMipPipeline.h>
#include <cuda/CudaResources.h>
#include <cudaPipelines/CudaPathTracingPipeline.h>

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
	//std::unique_ptr<VulkanPipeline> vulkanPipeline;
	std::unique_ptr<VulkanRenderer> vulkanRenderer;
	//std::unique_ptr<VulkanBuffer> vertexBuffer;
	//std::unique_ptr<VulkanBuffer> indexBuffer;
	
	std::unique_ptr<VulkanImage> dicomImage;
	VkSampler dicomTextureSampler = VK_NULL_HANDLE;

	std::unique_ptr<VulkanImage> tfImage;
	VkSampler tfTextureSampler = VK_NULL_HANDLE;
	std::unique_ptr<VulkanBuffer> stagingBufferTF;

	//VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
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

	std::unique_ptr<VulkanImage> cudaOutputImage;
	std::unique_ptr<CudaResources> cudaResources;
	std::unique_ptr<CudaMipPipeline> cudaMipPipeline;

	std::unique_ptr<CudaPathTracingPipeline> cudaPathTracingPipeline;

	glm::mat4 prevViewProjMatrix{ 1.0f }; 

	//void createVertexBuffers();
	//void createIndexBuffers();

	void createDicomVolumeTextureImage();
	void createDicomVolumeTextureSampler();

	void createTransferFunctionTextureImage();
	void createTransferFunctionTextureSampler();

	void updateTransferFunctionTexture(const std::vector<TFControlPoint>& tfPoints);
	std::vector<uint8_t> generateTransferFunctionDataFromPoints(const std::vector<TFControlPoint>& tfPoints);

	//void createDescriptorPool();
	//void createDescriptorSets();

	void createComputeDescriptorSetLayout();
	void createComputeDescriptorSets();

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
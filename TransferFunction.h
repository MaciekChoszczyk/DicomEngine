#pragma once

#include "VulkanDevice.h"
#include "VulkanImage.h"
#include "VulkanBuffer.h"
#include "VulkanTypes.h"
#include "cuda/CudaResources.h"

#include <vulkan/vulkan.h>
#include <memory>
#include <vector>

class TransferFunction {
public:
	TransferFunction(VulkanDevice& vulkanDevice, CudaResources* cudaResources = nullptr);
	~TransferFunction() noexcept;

	TransferFunction(const TransferFunction&) = delete;
	TransferFunction& operator=(const TransferFunction&) = delete;

	void update();

	std::vector<TFControlPoint>& getPoints() noexcept { return tfPoints; }
	const std::vector<TFControlPoint>& getPoints() const noexcept { return tfPoints; }

	VkImageView getImageView() const noexcept { return tfImage->getImageView(); }
	VkSampler getSampler() const noexcept { return tfTextureSampler; }

private:
	void createImage();
	void createSampler();
	std::vector<uint8_t> generateDataFromPoints() const;

	VulkanDevice& vulkanDevice;
	CudaResources* cudaResources = nullptr;

	std::unique_ptr<VulkanImage> tfImage;
	VkSampler tfTextureSampler = VK_NULL_HANDLE;
	std::unique_ptr<VulkanBuffer> stagingBuffer;

	std::vector<TFControlPoint> tfPoints = {
		{ 0.0f,  0.0f, glm::vec3(0.0f, 0.0f, 0.0f) },
		{ 0.35f, 0.0f, glm::vec3(0.6f, 0.2f, 0.15f) },
		{ 0.55f, 0.8f, glm::vec3(0.9f, 0.1f, 0.1f) },
		{ 0.85f, 1.0f, glm::vec3(0.95f, 0.95f, 0.85f) },
		{ 1.0f,  1.0f, glm::vec3(1.0f, 1.0f, 1.0f) }
	};
};
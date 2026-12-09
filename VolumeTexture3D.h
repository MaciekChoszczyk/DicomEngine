#pragma once 

#include "VulkanDevice.h"
#include "VulkanImage.h"
#include "DicomLoader.h"
#include "cuda/CudaResources.h"

#include <vulkan/vulkan.h>
#include <memory>

class VolumeTexture3D {
public:
	VolumeTexture3D(VulkanDevice& vulkanDevice, const DicomLoader::VolumeData& volume, CudaResources* cudaResources = nullptr);
	~VolumeTexture3D() noexcept;

	VolumeTexture3D(const VolumeTexture3D&) = delete;
	VolumeTexture3D& operator=(const VolumeTexture3D&) = delete;

	VkImageView getImageView() const noexcept { return volumeImage->getImageView(); }
	VkSampler getSampler() const noexcept { return volumeSampler; }

private:
	void createImage(const DicomLoader::VolumeData& volume);
	void createSampler();

	VulkanDevice& vulkanDevice;
	std::unique_ptr<VulkanImage> volumeImage;
	VkSampler volumeSampler = VK_NULL_HANDLE;
};
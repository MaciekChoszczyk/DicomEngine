#include "VolumeTexture3D.h"
#include "VulkanBuffer.h"

#include <stdexcept>

VolumeTexture3D::VolumeTexture3D(VulkanDevice& vulkanDevice, const DicomLoader::VolumeData& volume, CudaResources* cudaResources)
	: vulkanDevice(vulkanDevice) {
	createImage(volume);
	createSampler();

	if (cudaResources) {
		cudaResources->uploadVolume3D(volume.pixelData.data(), volume.width, volume.height, volume.depth);
	}
}

VolumeTexture3D::~VolumeTexture3D() noexcept {
	if (volumeSampler != VK_NULL_HANDLE) {
		vkDestroySampler(vulkanDevice.getDevice(), volumeSampler, nullptr);
	}
}

void VolumeTexture3D::createImage(const DicomLoader::VolumeData& volume) {
	VkDeviceSize imageSize = volume.pixelData.size();

	VulkanBuffer stagingBuffer(
		vulkanDevice,
		imageSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU
	);

	stagingBuffer.writeToBuffer(volume.pixelData.data(), imageSize);

	volumeImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		volume.width,
		volume.height,
		VK_FORMAT_R16_UNORM,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY,
		VK_IMAGE_ASPECT_COLOR_BIT,
		volume.depth,
		false,
		0,
		true
	);

	volumeImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	volumeImage->copyFromBuffer(stagingBuffer.getBuffer());
	volumeImage->transitionLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void VolumeTexture3D::createSampler() {
	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = VK_FILTER_LINEAR;
	samplerInfo.minFilter = VK_FILTER_LINEAR;
	samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.anisotropyEnable = VK_FALSE;
	samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
	samplerInfo.unnormalizedCoordinates = VK_FALSE;
	samplerInfo.compareEnable = VK_FALSE;
	samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;

	if (vkCreateSampler(vulkanDevice.getDevice(), &samplerInfo, nullptr, &volumeSampler) != VK_SUCCESS) {
		throw std::runtime_error("failed to create volume texture sampler!");
	}
}
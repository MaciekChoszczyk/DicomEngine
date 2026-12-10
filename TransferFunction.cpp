#include "TransferFunction.h"

#include <cuda_runtime.h>
#include <algorithm>
#include <stdexcept>

TransferFunction::TransferFunction(VulkanDevice& vulkanDevice, CudaResources* cudaResources)
	: vulkanDevice(vulkanDevice), cudaResources(cudaResources) {
	createImage();
	createSampler();
	update();
}

TransferFunction::~TransferFunction() noexcept {
	if (tfTextureSampler != VK_NULL_HANDLE) {
		vkDestroySampler(vulkanDevice.getDevice(), tfTextureSampler, nullptr);
	}
}

void TransferFunction::createImage() {
	const uint32_t tfWidth = 256;
	const uint32_t tfHeight = 1;
	VkDeviceSize imageSize = tfWidth * tfHeight * 4;

	stagingBuffer = std::make_unique<VulkanBuffer>(
		vulkanDevice,
		imageSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU
	);

	tfImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		tfWidth,
		tfHeight,
		VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY,
		VK_IMAGE_ASPECT_COLOR_BIT
	);
}

void TransferFunction::createSampler() {
	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = VK_FILTER_LINEAR;
	samplerInfo.minFilter = VK_FILTER_LINEAR;
	samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.anisotropyEnable = VK_FALSE;
	samplerInfo.maxAnisotropy = 1.0f;
	samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	samplerInfo.unnormalizedCoordinates = VK_FALSE;

	if (vkCreateSampler(vulkanDevice.getDevice(), &samplerInfo, nullptr, &tfTextureSampler) != VK_SUCCESS) {
		throw std::runtime_error("failed to create transfer function texture sampler!");
	}
}

std::vector<uint8_t> TransferFunction::generateDataFromPoints() const {
	const uint32_t tfWidth = 256;
	std::vector<uint8_t> data(tfWidth * 4);

	if (tfPoints.empty()) {
		std::fill(data.begin(), data.end(), 0);
		return data;
	}

	for (uint32_t i = 0; i < tfWidth; i++) {
		float x = static_cast<float>(i) / static_cast<float>(tfWidth - 1);
		glm::vec3 color(0.0f);
		float alpha = 0.0f;

		if (x <= tfPoints.front().x) {
			color = tfPoints.front().color;
			alpha = tfPoints.front().y;
		} else if (x >= tfPoints.back().x) {
			color = tfPoints.back().color;
			alpha = tfPoints.back().y;
		} else {
			for (size_t p = 0; p + 1 < tfPoints.size(); p++) {
				if (x >= tfPoints[p].x && x <= tfPoints[p + 1].x) {
					float segmentWidth = tfPoints[p + 1].x - tfPoints[p].x;
					float t = (segmentWidth > 0.00001f) ? ((x - tfPoints[p].x) / segmentWidth) : 0.0f;

					color = glm::mix(tfPoints[p].color, tfPoints[p + 1].color, t);
					alpha = glm::mix(tfPoints[p].y, tfPoints[p + 1].y, t);
					break;
				}
			}
		}

		data[i * 4 + 0] = static_cast<uint8_t>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 1] = static_cast<uint8_t>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 2] = static_cast<uint8_t>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 3] = static_cast<uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
	}

	return data;
}

void TransferFunction::update() {
	if (!stagingBuffer || !tfImage) return;

	std::vector<uint8_t> tfData = generateDataFromPoints();
	stagingBuffer->writeToBuffer(tfData.data(), tfData.size());

	tfImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	tfImage->copyFromBuffer(stagingBuffer->getBuffer());
	tfImage->transitionLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

	if (cudaResources) {
		const uint32_t tfWidth = static_cast<uint32_t>(tfData.size() / 4);
		std::vector<float4> tfFloatData(tfWidth);
		for (uint32_t i = 0; i < tfWidth; ++i) {
			tfFloatData[i] = make_float4(
				tfData[i * 4 + 0] / 255.0f,
				tfData[i * 4 + 1] / 255.0f,
				tfData[i * 4 + 2] / 255.0f,
				tfData[i * 4 + 3] / 255.0f
			);
		}
		cudaResources->uploadTransferFunction1D(tfFloatData.data(), tfWidth);
	}
}
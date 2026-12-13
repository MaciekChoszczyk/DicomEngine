#pragma once

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <memory>
#include "VulkanTypes.h"

struct ShaderContext {
	glm::mat4 viewMatrix;
	glm::mat4 projMatrix;
	glm::mat4 invViewProj;
	glm::vec3 cameraPos;
	float time;
	uint32_t currentFrame;

	float windowCenter;
	float windowWidth;
	glm::vec4 volumeScale;
};

class IVolumePipeline {
public:
	virtual ~IVolumePipeline() = default;

	virtual void recordCompute(VkCommandBuffer commandBuffer, const WindowingPushConstant& pushConstant) = 0;
	virtual void updateVolumeDescriptors(VkImageView volumeView, VkSampler volumeSampler) = 0;

	virtual VkImage getOutputImage() const = 0;

	virtual void onResize(uint32_t width, uint32_t height) = 0;
};
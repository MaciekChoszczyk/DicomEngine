#pragma once

#include "IVolumePipeline.h"
#include "VulkanDevice.h"
#include "VulkanImage.h"
#include "VulkanComputePipeline.h"
#include "VulkanTypes.h"

#include <memory>
#include <vulkan/vulkan.h>

class MipPipeline : public IVolumePipeline {
public:
	MipPipeline(VulkanDevice& vulkanDevice, VkImageView dicomImageView, VkSampler dicomSampler, uint32_t width, uint32_t height);

	~MipPipeline() override;

	MipPipeline(const MipPipeline&) = delete;
	MipPipeline& operator=(const MipPipeline&) = delete;

	void recordCompute(VkCommandBuffer commandBuffer, const WindowingPushConstant& pushConstant) override;
    void updateVolumeDescriptors(VkImageView volumeView, VkSampler volumeSampler) override;

    VkImage getOutputImage() const { return vulkanOutputImage->getImage(); }
	void onResize(uint32_t width, uint32_t height) override;


private:
    void createOutputImage();
    void createDescriptorSetLayout();
    void createDescriptorPool();
    void createDescriptorSet();
    void updateDescriptorSet();

    void createComputePipeline();

    VulkanDevice& vulkanDevice;
    VkImageView dicomImageView;
    VkSampler dicomSampler;

    uint32_t width;
    uint32_t height;

    std::unique_ptr<VulkanImage> vulkanOutputImage;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    std::unique_ptr<VulkanComputePipeline> vulkanComputePipeline;
};
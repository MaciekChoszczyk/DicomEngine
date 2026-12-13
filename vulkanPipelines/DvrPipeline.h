#pragma once

#include "IVolumePipeline.h"
#include "VulkanDevice.h"
#include "VulkanImage.h"
#include "VulkanComputePipeline.h"
#include "VulkanTypes.h"

#include <memory>
#include <vulkan/vulkan.h>

class DvrPipeline : public IVolumePipeline {
public:
    DvrPipeline(VulkanDevice& vulkanDevice, VkImageView dicomImageView, VkSampler dicomSampler, VkImageView  tfImageView, 
        VkSampler tfSampler, uint32_t width, uint32_t height);

    ~DvrPipeline() override;

    DvrPipeline(const DvrPipeline&) = delete;
    DvrPipeline& operator=(const DvrPipeline&) = delete;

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

	VkImageView tfImageView;
	VkSampler tfSampler;

    uint32_t width;
    uint32_t height;

    std::unique_ptr<VulkanImage> vulkanOutputImage;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    std::unique_ptr<VulkanComputePipeline> vulkanComputePipeline;
};
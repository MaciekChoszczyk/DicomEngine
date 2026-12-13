#include <vulkanPipelines/PathTraceRawPipeline.h>
#include <array>

PathTraceRawPipeline::PathTraceRawPipeline(VulkanDevice& vulkanDevice, VkImageView dicomImageView, VkSampler dicomSampler,
	VkImageView tfImageView, VkSampler tfSampler,
	uint32_t width, uint32_t height) : vulkanDevice(vulkanDevice), dicomImageView(dicomImageView), dicomSampler(dicomSampler),
	tfImageView(tfImageView), tfSampler(tfSampler),
	width(width), height(height) {

	createOutputImage();
	createAccumImage();
	
	createDescriptorSetLayout();
	createDescriptorPool();
	createDescriptorSet();
	updateDescriptorSet();

	createComputePipeline();
}

PathTraceRawPipeline::~PathTraceRawPipeline() {
	if (descriptorPool != VK_NULL_HANDLE) {
		vkDestroyDescriptorPool(vulkanDevice.getDevice(), descriptorPool, nullptr);
	}

	if (descriptorSetLayout != VK_NULL_HANDLE) {
		vkDestroyDescriptorSetLayout(vulkanDevice.getDevice(), descriptorSetLayout, nullptr);
	}
}

void PathTraceRawPipeline::recordCompute(VkCommandBuffer commandBuffer, const WindowingPushConstant& pushConstant) {

	std::array<VkImageMemoryBarrier, 2> prepareForComputeBarriers{};
	// outputImage
	prepareForComputeBarriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	prepareForComputeBarriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	prepareForComputeBarriers[0].newLayout = VK_IMAGE_LAYOUT_GENERAL;
	prepareForComputeBarriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarriers[0].image = vulkanOutputImage->getImage();
	prepareForComputeBarriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	prepareForComputeBarriers[0].subresourceRange.baseMipLevel = 0;
	prepareForComputeBarriers[0].subresourceRange.levelCount = 1;
	prepareForComputeBarriers[0].subresourceRange.baseArrayLayer = 0;
	prepareForComputeBarriers[0].subresourceRange.layerCount = 1;

	prepareForComputeBarriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	prepareForComputeBarriers[0].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

	// accumImage
	prepareForComputeBarriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	prepareForComputeBarriers[1].oldLayout = VK_IMAGE_LAYOUT_GENERAL; // same layout cause we need to store/load both functionality
	prepareForComputeBarriers[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
	prepareForComputeBarriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarriers[1].image = vulkanAccumImage->getImage();
	prepareForComputeBarriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	prepareForComputeBarriers[1].subresourceRange.baseMipLevel = 0;
	prepareForComputeBarriers[1].subresourceRange.levelCount = 1;
	prepareForComputeBarriers[1].subresourceRange.baseArrayLayer = 0;
	prepareForComputeBarriers[1].subresourceRange.layerCount = 1;
	
	// later add srcAccessMask = 0, dstAccessMask = Write_bit if(sampleIndex = 0) [camera moved]
	prepareForComputeBarriers[1].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
	prepareForComputeBarriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		static_cast<uint32_t>(prepareForComputeBarriers.size()), prepareForComputeBarriers.data()
	);

	vkCmdBindPipeline(
		commandBuffer,
		VK_PIPELINE_BIND_POINT_COMPUTE,
		vulkanComputePipeline->getPipeline()
	);

	VkDescriptorSet sets[] = { descriptorSet };
	vkCmdBindDescriptorSets(
		commandBuffer,
		VK_PIPELINE_BIND_POINT_COMPUTE,
		vulkanComputePipeline->getPipelineLayout(),
		0,
		1,
		sets,
		0,
		nullptr
	);

	vkCmdPushConstants(
		commandBuffer,
		vulkanComputePipeline->getPipelineLayout(),
		VK_SHADER_STAGE_COMPUTE_BIT,
		0,
		sizeof(WindowingPushConstant),
		&pushConstant
	);

	uint32_t groupCountX = (width + 15) / 16;
	uint32_t groupCountY = (height + 7) / 8;

	vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

	// barrier for future blit from outputImage
	VkImageMemoryBarrier barrier{};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.pNext = nullptr;
	barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = vulkanOutputImage->getImage();
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = 1;

	barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		0,
		0,
		nullptr,
		0,
		nullptr,
		1,
		&barrier
	);
}

void PathTraceRawPipeline::updateVolumeDescriptors(VkImageView volumeView, VkSampler volumeSampler) {
	dicomImageView = volumeView;
	dicomSampler = volumeSampler;
	updateDescriptorSet();
}

void PathTraceRawPipeline::onResize(uint32_t newWidth, uint32_t newHeight) {
	width = newWidth;
	height = newHeight;
	// todo implement later
}

void PathTraceRawPipeline::createOutputImage() {
	vulkanOutputImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		width,
		height,
		VK_FORMAT_R32G32B32A32_SFLOAT,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
		VMA_MEMORY_USAGE_AUTO,
		VK_IMAGE_ASPECT_COLOR_BIT,
		1,
		0,
		VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT
	);
		
	vulkanOutputImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

}

void PathTraceRawPipeline::createAccumImage() {
	vulkanAccumImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		width,
		height,
		VK_FORMAT_R32G32B32A32_SFLOAT,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
		VMA_MEMORY_USAGE_AUTO,
		VK_IMAGE_ASPECT_COLOR_BIT,
		1,
		0,
		VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT
	);

	vulkanAccumImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
}

void PathTraceRawPipeline::createDescriptorSetLayout() {
	std::array<VkDescriptorSetLayoutBinding, 4> bindings{};
	
	// outputImage
	bindings[0].binding = 0;
	bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[0].descriptorCount = 1;
	bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	// volumeData
	bindings[1].binding = 1;
	bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	bindings[1].descriptorCount = 1;
	bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	// accumImage
	bindings[2].binding = 2;
	bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[2].descriptorCount = 1;
	bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	// tf data
	bindings[3].binding = 3;
	bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	bindings[3].descriptorCount = 1;
	bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	VkDescriptorSetLayoutCreateInfo createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	createInfo.bindingCount = static_cast<uint32_t>(bindings.size());
	createInfo.pBindings = bindings.data();

	if (vkCreateDescriptorSetLayout(vulkanDevice.getDevice(), &createInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS) {
		throw std::runtime_error("failed to create DescriptorSetLayout PathTraceRawPipeline");
	}
}

void PathTraceRawPipeline::createDescriptorPool() {
	std::array<VkDescriptorPoolSize, 3> descriptorPoolSizes{};

	descriptorPoolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorPoolSizes[0].descriptorCount = 1;

	// ( volume + tf -> that's why count = 2 )

	descriptorPoolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorPoolSizes[1].descriptorCount = 2;

	descriptorPoolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorPoolSizes[2].descriptorCount = 1;

	VkDescriptorPoolCreateInfo createInfo{};

	createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	createInfo.maxSets = 1;
	createInfo.poolSizeCount = static_cast<uint32_t>(descriptorPoolSizes.size());
	createInfo.pPoolSizes = descriptorPoolSizes.data();

	if (vkCreateDescriptorPool(vulkanDevice.getDevice(), &createInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
		throw std::runtime_error("failed to create descriptorPool PathTraceRawPipeline");
	}
}

void PathTraceRawPipeline::createDescriptorSet() {

	VkDescriptorSetAllocateInfo allocateInfo{};
	allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocateInfo.pNext = nullptr;
	allocateInfo.descriptorPool = descriptorPool;
	allocateInfo.descriptorSetCount = 1;
	allocateInfo.pSetLayouts = &descriptorSetLayout;

	if (vkAllocateDescriptorSets(vulkanDevice.getDevice(), &allocateInfo, &descriptorSet) != VK_SUCCESS) {
		throw std::runtime_error("failed to create DescriptorSets PathTraceRawPipeline");
	}
}

void PathTraceRawPipeline::updateDescriptorSet() {
	VkDescriptorImageInfo storageImageInfo{};
	storageImageInfo.imageView = vulkanOutputImage->getImageView();
	storageImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	VkDescriptorImageInfo volumeImageInfo{};
	volumeImageInfo.sampler = dicomSampler;
	volumeImageInfo.imageView = dicomImageView;
	volumeImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	VkDescriptorImageInfo accumImageInfo{};
	accumImageInfo.imageView = vulkanAccumImage->getImageView();
	accumImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	VkDescriptorImageInfo tfImageInfo{};
	tfImageInfo.sampler = tfSampler;
	tfImageInfo.imageView = tfImageView;
	tfImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	std::array<VkWriteDescriptorSet, 4> descriptorWrites{};
	descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[0].dstSet = descriptorSet;
	descriptorWrites[0].dstBinding = 0;
	descriptorWrites[0].dstArrayElement = 0;
	descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[0].descriptorCount = 1;
	descriptorWrites[0].pImageInfo = &storageImageInfo;

	descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[1].dstSet = descriptorSet;
	descriptorWrites[1].dstBinding = 1;
	descriptorWrites[1].dstArrayElement = 0;
	descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorWrites[1].descriptorCount = 1;
	descriptorWrites[1].pImageInfo = &volumeImageInfo;

	descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[2].dstSet = descriptorSet;
	descriptorWrites[2].dstBinding = 2;
	descriptorWrites[2].dstArrayElement = 0;
	descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[2].descriptorCount = 1;
	descriptorWrites[2].pImageInfo = &accumImageInfo;

	descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[3].dstSet = descriptorSet;
	descriptorWrites[3].dstBinding = 3;
	descriptorWrites[3].dstArrayElement = 0;
	descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorWrites[3].descriptorCount = 1;
	descriptorWrites[3].pImageInfo = &tfImageInfo;

	vkUpdateDescriptorSets(
		vulkanDevice.getDevice(),
		static_cast<uint32_t>(descriptorWrites.size()),
		descriptorWrites.data(),
		0,
		nullptr
	);
}

void PathTraceRawPipeline::createComputePipeline() {
	vulkanComputePipeline = std::make_unique<VulkanComputePipeline>(
		vulkanDevice,
		"./shaders/P.comp.spv",
		descriptorSetLayout,
		sizeof(WindowingPushConstant)
	);
}
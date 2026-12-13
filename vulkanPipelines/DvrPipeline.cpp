#include <vulkanPipelines/DvrPipeline.h>
#include <array>

DvrPipeline::DvrPipeline(VulkanDevice& vulkanDevice,
	VkImageView dicomImageView, VkSampler dicomSampler, VkImageView tfImageView, VkSampler tfSampler, uint32_t width, uint32_t height)
	: vulkanDevice(vulkanDevice), dicomImageView(dicomImageView), dicomSampler(dicomSampler),
	tfImageView(tfImageView), tfSampler(tfSampler), width(width), height(height) {
	createOutputImage();
	createDescriptorSetLayout();
	createDescriptorPool();
	createDescriptorSet();
	updateDescriptorSet();
	createComputePipeline();
}

DvrPipeline::~DvrPipeline() {

	if (descriptorPool != VK_NULL_HANDLE) {
		vkDestroyDescriptorPool(vulkanDevice.getDevice(), descriptorPool, nullptr);
	}

	if (descriptorSetLayout != VK_NULL_HANDLE) {
		vkDestroyDescriptorSetLayout(vulkanDevice.getDevice(), descriptorSetLayout, nullptr);
	}
}

void DvrPipeline::recordCompute(VkCommandBuffer commandBuffer, const WindowingPushConstant& pushConstant /* const ShaderContext& context */) {

	VkImageMemoryBarrier prepareForComputeBarrier{};
	prepareForComputeBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	prepareForComputeBarrier.pNext = nullptr;
	prepareForComputeBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	prepareForComputeBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
	prepareForComputeBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	prepareForComputeBarrier.image = vulkanOutputImage->getImage();
	prepareForComputeBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	prepareForComputeBarrier.subresourceRange.baseMipLevel = 0;
	prepareForComputeBarrier.subresourceRange.levelCount = 1;
	prepareForComputeBarrier.subresourceRange.baseArrayLayer = 0;
	prepareForComputeBarrier.subresourceRange.layerCount = 1;

	prepareForComputeBarrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	prepareForComputeBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &prepareForComputeBarrier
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
	uint32_t groupCountY = (height + 15) / 16;

	vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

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

void DvrPipeline::updateVolumeDescriptors(VkImageView volumeView, VkSampler volumeSampler) {
	dicomImageView = volumeView;
	dicomSampler = volumeSampler;
	updateDescriptorSet();
}

void DvrPipeline::onResize(uint32_t newWidth, uint32_t newHeight) {
	width = newWidth;
	height = newHeight;
	// todo implement later
}

void DvrPipeline::createOutputImage() {
	vulkanOutputImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		width,
		height,
		VK_FORMAT_R32G32B32A32_SFLOAT,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_AUTO,
		VK_IMAGE_ASPECT_COLOR_BIT,
		1,
		0,
		VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT
	);

	vulkanOutputImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); // src_optimal because we set barrier in start of recordCompute() with same layouts
}

void DvrPipeline::createDescriptorSetLayout() {


	std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
	// storage Image ( to blit )
	bindings[0].binding = 0;
	bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[0].descriptorCount = 1;
	bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	// volume data
	bindings[1].binding = 1;
	bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	bindings[1].descriptorCount = 1;
	bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	// tf data
	bindings[2].binding = 2;
	bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	bindings[2].descriptorCount = 1;
	bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	VkDescriptorSetLayoutCreateInfo createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	createInfo.pNext = nullptr;
	createInfo.bindingCount = static_cast<uint32_t>(bindings.size());
	createInfo.pBindings = bindings.data();

	if (vkCreateDescriptorSetLayout(vulkanDevice.getDevice(), &createInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS) {
		throw std::runtime_error("Failed to create descriptorSetLayout MIP");
	}
}

void DvrPipeline::createDescriptorPool() {
	// ( volume + tf -> that's why count = 2 )
	std::array<VkDescriptorPoolSize, 2> descriptorPoolSizes{};
	descriptorPoolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorPoolSizes[0].descriptorCount = 2;

	descriptorPoolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorPoolSizes[1].descriptorCount = 1;


	VkDescriptorPoolCreateInfo createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	createInfo.maxSets = 1;
	createInfo.poolSizeCount = static_cast<uint32_t>(descriptorPoolSizes.size());
	createInfo.pPoolSizes = descriptorPoolSizes.data();

	if (vkCreateDescriptorPool(vulkanDevice.getDevice(), &createInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
		throw std::runtime_error("failed to create descriptor pool! MIP");
	}
}

void DvrPipeline::createDescriptorSet() {
	VkDescriptorSetAllocateInfo allocateInfo{};
	allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocateInfo.pNext = nullptr;
	allocateInfo.descriptorPool = descriptorPool;
	allocateInfo.descriptorSetCount = 1;
	allocateInfo.pSetLayouts = &descriptorSetLayout;

	if (vkAllocateDescriptorSets(vulkanDevice.getDevice(), &allocateInfo, &descriptorSet) != VK_SUCCESS) {
		throw std::runtime_error("failed to allocate descriptor set! MIP");
	}
}

void DvrPipeline::updateDescriptorSet() {
	VkDescriptorImageInfo storageImageInfo{};
	storageImageInfo.imageView = vulkanOutputImage->getImageView();
	storageImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	VkDescriptorImageInfo volumeImageInfo{};
	volumeImageInfo.sampler = dicomSampler;
	volumeImageInfo.imageView = dicomImageView;
	volumeImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	VkDescriptorImageInfo tfImageInfo{};
	tfImageInfo.sampler = tfSampler;
	tfImageInfo.imageView = tfImageView;
	tfImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	std::array<VkWriteDescriptorSet, 3> descriptorWrites{};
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
	descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorWrites[2].descriptorCount = 1;
	descriptorWrites[2].pImageInfo = &tfImageInfo;

	vkUpdateDescriptorSets(
		vulkanDevice.getDevice(),
		static_cast<uint32_t>(descriptorWrites.size()),
		descriptorWrites.data(),
		0,
		nullptr
	);
}

void DvrPipeline::createComputePipeline() {
	vulkanComputePipeline = std::make_unique<VulkanComputePipeline>(
		vulkanDevice,
		"./shaders/DVR.comp.spv",
		descriptorSetLayout,
		sizeof(WindowingPushConstant)
	);
}




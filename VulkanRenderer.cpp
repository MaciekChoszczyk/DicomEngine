#include "VulkanRenderer.h"

#include <stdexcept>

VulkanRenderer::VulkanRenderer(VulkanDevice& vulkanDevice, VulkanSwapChain& vulkanSwapChain, VulkanWindow& vulkanWindow)
: vulkanDevice(vulkanDevice), vulkanSwapChain(vulkanSwapChain), vulkanWindow(vulkanWindow) {
	createCommandPool();
	createCommandBuffers();
	createSyncObjects();
}

VulkanRenderer::~VulkanRenderer() {
	freeCommandBuffers();

	vkDestroyCommandPool(vulkanDevice.getDevice(), commandPool, nullptr);

	for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
		vkDestroySemaphore(vulkanDevice.getDevice(), imageAvailableSemaphores[i], nullptr);
		vkDestroyFence(vulkanDevice.getDevice(), inFlightFences[i], nullptr);
	}

	for (size_t i = 0; i < renderFinishedSemaphores.size(); i++) {
		vkDestroySemaphore(vulkanDevice.getDevice(), renderFinishedSemaphores[i], nullptr);
	}
}

VkCommandBuffer VulkanRenderer::beginFrame() {
	vkWaitForFences(vulkanDevice.getDevice(), 1, &inFlightFences[currentFrame], VK_TRUE, UINT64_MAX);

	VkResult result = vkAcquireNextImageKHR(
		vulkanDevice.getDevice(),
		vulkanSwapChain.getSwapChain(),
		UINT64_MAX,
		imageAvailableSemaphores[currentFrame],
		VK_NULL_HANDLE,
		&currentImageIndex
	);

	if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
		throw std::runtime_error("failed to acquire swap chain image!");
	}

	if (imagesInFlight[currentImageIndex] != VK_NULL_HANDLE) {
		vkWaitForFences(vulkanDevice.getDevice(), 1, &imagesInFlight[currentImageIndex], VK_TRUE, UINT64_MAX);
	}

	imagesInFlight[currentImageIndex] = inFlightFences[currentFrame];

	vkResetFences(vulkanDevice.getDevice(), 1, &inFlightFences[currentFrame]);

	vkResetCommandBuffer(commandBuffers[currentFrame], 0);

	VkCommandBufferBeginInfo beginInfo{};
	beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	vkBeginCommandBuffer(commandBuffers[currentFrame], &beginInfo);

	isFrameStarted = true;
	return commandBuffers[currentFrame];
}

void VulkanRenderer::endFrame() {
	if (vkEndCommandBuffer(commandBuffers[currentFrame]) != VK_SUCCESS) {
		throw std::runtime_error("failed to end commandbuffer");
	}

	VkSubmitInfo submitInfo{};
	submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	VkSemaphore waitSemaphores[] = { imageAvailableSemaphores[currentFrame] };


	VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };

	submitInfo.waitSemaphoreCount = 1;
	submitInfo.pWaitSemaphores = waitSemaphores;
	submitInfo.pWaitDstStageMask = waitStages;

	submitInfo.commandBufferCount = 1;
	submitInfo.pCommandBuffers = &commandBuffers[currentFrame];

	VkSemaphore signalSemaphores[] = { renderFinishedSemaphores[currentImageIndex] };
	submitInfo.signalSemaphoreCount = 1;
	submitInfo.pSignalSemaphores = signalSemaphores;

	if (vkQueueSubmit(vulkanDevice.getGraphicsQueue(), 1, &submitInfo, inFlightFences[currentFrame]) != VK_SUCCESS) {
		throw std::runtime_error("failed to queue submit");
	}

	VkPresentInfoKHR presentInfo{};

	presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = signalSemaphores;

	VkSwapchainKHR swapChains[] = { vulkanSwapChain.getSwapChain() };
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = swapChains;
	presentInfo.pImageIndices = &currentImageIndex;

	VkResult presentResult = vkQueuePresentKHR(vulkanDevice.getPresentQueue(), &presentInfo);
	if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
		// okno zmieniło stan/rozmiar — na razie nie wywalaj silnika
	} else if (presentResult != VK_SUCCESS) {
		throw std::runtime_error("failed to queue present");
	}

	//if (vkQueuePresentKHR(vulkanDevice.getPresentQueue(), &presentInfo) != VK_SUCCESS) {
	//	throw std::runtime_error("failed to queue present");
	//}

	isFrameStarted = false;
	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}


void VulkanRenderer::beginSwapChainRenderPass(VkCommandBuffer commandBuffer, const VulkanRenderPass& vulkanRenderPass,
	const VulkanFramebuffers& vulkanFramebuffers) {

	VkClearValue clearColor = { {{0.01f, 0.01f, 0.03f, 1.0f}} };

	VkRenderPassBeginInfo beginInfo{};
	beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	beginInfo.renderPass = vulkanRenderPass.getRenderPass();
	beginInfo.framebuffer = vulkanFramebuffers.getFramebuffers()[currentImageIndex];
	beginInfo.renderArea.offset = { 0, 0 };
	beginInfo.renderArea.extent = vulkanSwapChain.getExtent();
	beginInfo.clearValueCount = 1;
	beginInfo.pClearValues = &clearColor;

	vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

	VkViewport viewport{};

	viewport.width = vulkanSwapChain.getExtent().width;
	viewport.height = vulkanSwapChain.getExtent().height;
	viewport.minDepth = 0.0f;
	viewport.maxDepth = 1.0f;

	vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

	VkRect2D scissor{};
	scissor.offset = { 0,0 };
	scissor.extent = vulkanSwapChain.getExtent();

	vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
}

void VulkanRenderer::endSwapChainRenderPass(VkCommandBuffer commandBuffer) {
	vkCmdEndRenderPass(commandBuffer);
}

void VulkanRenderer::blitToSwapChain(VkCommandBuffer commandBuffer, VkImage sourceImage) {
	VkImage currentSwapImage = vulkanSwapChain.getImages()[currentImageIndex];
	VkExtent2D extent = vulkanSwapChain.getExtent();

	VkImageMemoryBarrier swapchainBarrier{};
	swapchainBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	swapchainBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	swapchainBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	swapchainBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	swapchainBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	swapchainBarrier.image = currentSwapImage;
	swapchainBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	swapchainBarrier.srcAccessMask = 0;
	swapchainBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &swapchainBarrier
	);

	VkImageBlit blitRegion{};
	blitRegion.srcOffsets[0] = { 0, 0, 0 };
	blitRegion.srcOffsets[1] = { static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1 };
	blitRegion.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

	blitRegion.dstOffsets[0] = { 0, 0, 0 };
	blitRegion.dstOffsets[1] = { static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1 };
	blitRegion.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

	vkCmdBlitImage(
		commandBuffer,
		sourceImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		currentSwapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		1, &blitRegion,
		VK_FILTER_LINEAR
	);

	swapchainBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	swapchainBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	swapchainBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	swapchainBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &swapchainBarrier
	);
}

void VulkanRenderer::createCommandPool() {
	VkCommandPoolCreateInfo createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	createInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	createInfo.queueFamilyIndex = vulkanDevice.getQueueFamilies().graphicsFamily.value();

	if (vkCreateCommandPool(vulkanDevice.getDevice(), &createInfo, nullptr, &commandPool) != VK_SUCCESS) {
		throw std::runtime_error("failed to create commandPool");
	}
}

void VulkanRenderer::createCommandBuffers() {
	commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);

	VkCommandBufferAllocateInfo allocateInfo{};
	allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocateInfo.commandPool = commandPool;
	allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocateInfo.commandBufferCount = static_cast<uint32_t>(commandBuffers.size());

	if (vkAllocateCommandBuffers(vulkanDevice.getDevice(), &allocateInfo, commandBuffers.data()) != VK_SUCCESS) {
		throw std::runtime_error("failed to create commandBuffrs");
	}
}

void VulkanRenderer::createSyncObjects() {
	size_t imageCount = vulkanSwapChain.getImageViews().size();
	

	imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
	renderFinishedSemaphores.resize(imageCount);
	inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);
	imagesInFlight.resize(imageCount, VK_NULL_HANDLE);

	VkSemaphoreCreateInfo semaphoreInfo{};
	semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

	VkFenceCreateInfo fenceInfo{};
	fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

	for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {

		if (vkCreateSemaphore(vulkanDevice.getDevice(), &semaphoreInfo, nullptr, &imageAvailableSemaphores[i]) != VK_SUCCESS) {
			throw std::runtime_error("failed to create semaphore image");
		}

		if (vkCreateFence(vulkanDevice.getDevice(), &fenceInfo, nullptr, &inFlightFences[i]) != VK_SUCCESS) {
			throw std::runtime_error("failed to create fence");
		}
	}

	for (size_t i = 0; i < imageCount; i++) {
		if (vkCreateSemaphore(vulkanDevice.getDevice(), &semaphoreInfo, nullptr, &renderFinishedSemaphores[i]) != VK_SUCCESS) {
			throw std::runtime_error("failed to create render finished semaphore!");
		}
	}
}

void VulkanRenderer::freeCommandBuffers() {
	if (!commandBuffers.empty()) {
		vkFreeCommandBuffers(vulkanDevice.getDevice(), commandPool, static_cast<uint32_t>(commandBuffers.size()), commandBuffers.data());
		commandBuffers.clear();
	}
}
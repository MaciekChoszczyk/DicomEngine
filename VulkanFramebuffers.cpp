#include <VulkanFramebuffers.h>

VulkanFramebuffers::VulkanFramebuffers(VulkanDevice& vulkanDevice, const VulkanSwapChain& vulkanSwapChain
	, const VulkanRenderPass& vulkanRenderPass) : vulkanDevice(vulkanDevice) {

	createFramebuffers(vulkanSwapChain, vulkanRenderPass);

}

VulkanFramebuffers::~VulkanFramebuffers() {
	for (size_t i = 0; i < framebuffers.size(); i++) {
		vkDestroyFramebuffer(vulkanDevice.getDevice(), framebuffers[i], nullptr);
	}
}

void VulkanFramebuffers::createFramebuffers(const VulkanSwapChain& vulkanSwapChain, const VulkanRenderPass& vulkanRenderPass) {
	const auto& imageViews = vulkanSwapChain.getImageViews();
	VkExtent2D extent = vulkanSwapChain.getExtent();

	framebuffers.resize(imageViews.size());

	for (size_t i = 0; i < imageViews.size(); i++) {
		VkFramebufferCreateInfo createInfo{};
		createInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		createInfo.renderPass = vulkanRenderPass.getRenderPass();
		createInfo.attachmentCount = 1;
		createInfo.pAttachments = &imageViews[i];
		createInfo.width = extent.width;
		createInfo.height = extent.height;
		createInfo.layers = 1;

		if (vkCreateFramebuffer(vulkanDevice.getDevice(), &createInfo, nullptr, &framebuffers[i]) != VK_SUCCESS) {
			throw std::runtime_error("failed to create frame buffer" + std::to_string(i));
		}
	}
}
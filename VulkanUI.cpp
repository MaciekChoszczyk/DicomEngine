#include "VulkanUI.h"
#include <stdexcept>
#include <array>

VulkanUI::VulkanUI(VulkanDevice& vulkanDevice, VulkanRenderPass& vulkanRenderPass, VulkanSwapChain& vulkanSwapChain, GLFWwindow* window) 
: vulkanDevice(vulkanDevice) {
	createDescriptorPool();
	
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	ImGui::StyleColorsDark();

	ImGui_ImplGlfw_InitForVulkan(window, true);

	ImGui_ImplVulkan_InitInfo initInfo{};
	initInfo.ApiVersion = VK_API_VERSION_1_4;
	initInfo.Instance = vulkanDevice.getInstance();
	initInfo.PhysicalDevice = vulkanDevice.getPhysicalDevice();
	initInfo.Device = vulkanDevice.getDevice();
	initInfo.QueueFamily = vulkanDevice.getQueueFamilies().graphicsFamily.value();
	initInfo.Queue = vulkanDevice.getGraphicsQueue();
	initInfo.PipelineCache = VK_NULL_HANDLE;
	initInfo.DescriptorPool = imguiPool;
	initInfo.MinImageCount = 2;
	initInfo.ImageCount = static_cast<uint32_t>(vulkanSwapChain.getImageViews().size());

	initInfo.PipelineInfoMain.RenderPass = vulkanRenderPass.getRenderPass();
	initInfo.PipelineInfoMain.Subpass = 0;
	initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

	if (!ImGui_ImplVulkan_Init(&initInfo)) {
		throw std::runtime_error("VulkanUI: Failed to initialize ImGui Vulkan backend");
	}

}

VulkanUI::~VulkanUI() noexcept {
	vkDeviceWaitIdle(vulkanDevice.getDevice());
	ImGui_ImplVulkan_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	if (imguiPool != VK_NULL_HANDLE) {
		vkDestroyDescriptorPool(vulkanDevice.getDevice(), imguiPool, nullptr);
		imguiPool = VK_NULL_HANDLE;
	}
}

void VulkanUI::createDescriptorPool() {
	std::array<VkDescriptorPoolSize, 11> poolSizes = {
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
	};

	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
	poolInfo.maxSets = 100 * static_cast<uint32_t>(poolSizes.size());
	poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
	poolInfo.pPoolSizes = poolSizes.data();

	if (vkCreateDescriptorPool(vulkanDevice.getDevice(), &poolInfo, nullptr, &imguiPool) != VK_SUCCESS) {
		throw std::runtime_error("VulkanUI: Failed to create ImGui descriptor pool!");
	}
}

void VulkanUI::beginFrame() {
	ImGui_ImplVulkan_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
}

void VulkanUI::renderControls(WindowingPushConstant& pushConstants, uint32_t& frameIndex) {
	ImGui::Begin("DICOM Volumetric Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Text("performance: %.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
	ImGui::Text("samples: %u", frameIndex);
	ImGui::Separator();

	ImGui::Text("(HU):");

	bool changed = false;
	changed |= ImGui::SliderFloat("(Center)", &pushConstants.windowCenter, -1000.0f, 1500.0f, "%.0f HU");
	changed |= ImGui::SliderFloat("(Width)", &pushConstants.windowWidth, 1.0f, 4000.0f, "%.0f HU");

	if (changed) {
		frameIndex = 0;
	}

	ImGui::End();
}

void VulkanUI::endFrame(VkCommandBuffer commandBuffer) {
	ImGui::Render();
	ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commandBuffer);
}
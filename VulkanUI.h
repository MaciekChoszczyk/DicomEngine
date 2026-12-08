#pragma once

#include "VulkanDevice.h"
#include "VulkanSwapChain.h"
#include "VulkanRenderPass.h"
#include "VulkanTypes.h"

#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>


class VulkanUI {
public:
	VulkanUI(VulkanDevice& vulkanDevice, VulkanRenderPass& vulkanRenderPass, VulkanSwapChain& vulkanSwapChain, GLFWwindow* window);
	~VulkanUI() noexcept;

	VulkanUI(const VulkanUI&) = delete;
	VulkanUI& operator=(const VulkanUI&) = delete;

	void beginFrame();
	void renderUI(UIState& state, std::vector<TFControlPoint>& tfPoints);
	void endFrame(VkCommandBuffer commandBuffer);
private:
	void renderDicomControls(UIState& state);
	void renderTransferFunctionControls(UIState& state, std::vector<TFControlPoint>& tfPoints);
	void createDescriptorPool();

	VulkanDevice& vulkanDevice;
	VkDescriptorPool imguiPool = VK_NULL_HANDLE;

	int draggedPoint = -1;

};

#include "VulkanWindow.h"

#include <stdexcept>

VulkanWindow::VulkanWindow(int width, int height, const std::string& title) 
	: width(width), height(height), title(title) {

	if (!glfwInit()) {
		throw std::runtime_error("failed to initialize GLFW");
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

	glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

	window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);

	if (!window) {
		glfwTerminate();
		throw std::runtime_error("Failed to create GLFW window");
	}
}

VulkanWindow::~VulkanWindow() {
	if (window) {
		glfwDestroyWindow(window);
	}
	glfwTerminate();
}

bool VulkanWindow::shouldClose() const {
	return glfwWindowShouldClose(window);
}

void VulkanWindow::pollEvents() const {
	glfwPollEvents();
}


void VulkanWindow::createSurface(VkInstance instance, VkSurfaceKHR* surface) const {
	if (glfwCreateWindowSurface(instance, window, nullptr, surface) != VK_SUCCESS) {
		throw std::runtime_error("Failed to create Vulkan window surface");
	}
}
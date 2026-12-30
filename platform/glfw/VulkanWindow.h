#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>

class VulkanWindow {
public:
	VulkanWindow(int width, int height, const std::string& title);
	~VulkanWindow() noexcept;

	VulkanWindow(const VulkanWindow&) = delete;
	VulkanWindow& operator=(const VulkanWindow&) = delete;

	bool shouldClose() const;
	void pollEvents() const;

	void createSurface(VkInstance instance, VkSurfaceKHR* surface) const;
	GLFWwindow* getGLFWwindow() const { return window; }

	int getWidth() const { return width; }
	int getHeight() const { return height; }

private:
	int width;
	int height;
	std::string title;
	GLFWwindow* window = nullptr;
};

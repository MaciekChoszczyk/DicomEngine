#pragma once

#include "input/InputSnapshot.h"

#include <array>

#ifdef _DEBUG
#include <iostream>
#endif

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>

class GlfwInput {
public:
	GlfwInput() = default;
	~GlfwInput() = default;

	void init(GLFWwindow* window);
	void update();
	void packToSnapshot(InputSnapshot& out) const;

	static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
	static void cursorPosCallback(GLFWwindow* window, double xpos, double ypos);
	static void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
	static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);

	bool isKeyPressed(int key) const;
	bool isMouseButtonPressed(int button) const;

	double getMousePosX() const;
	double getMousePosY() const;
	glm::vec2 getMousePosXY() const;

	double getMouseDeltaX() const;
	double getMouseDeltaY() const;
	glm::vec2 getMouseDeltaXY() const;

	double getScrollY() const;


private:
	std::array<bool, GLFW_KEY_LAST + 1> keys{};
	std::array<bool, GLFW_MOUSE_BUTTON_LAST + 1> mouse{};
	double lastX = 0.0;
	double lastY = 0.0;
	double deltaX = 0.0;
	double deltaY = 0.0;
	bool firstMouse = true;
	double scrollY = 0.0;
};
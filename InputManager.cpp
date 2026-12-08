#include "InputManager.h"

void InputManager::init(GLFWwindow* window) {
	glfwSetWindowUserPointer(window, this);

	glfwSetKeyCallback(window, keyCallback);
	glfwSetCursorPosCallback(window, cursorPosCallback);
	glfwSetMouseButtonCallback(window, mouseButtonCallback);
	glfwSetScrollCallback(window, scrollCallback);
}

void InputManager::update() {
	deltaX = 0.0;
	deltaY = 0.0;
	scrollY = 0.0;
}

void InputManager::keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
	auto* self = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }

	if (key >= 0 && key <= GLFW_KEY_LAST) {
		if (action == GLFW_PRESS) {
			self->keys[key] = true;
		} else if (action == GLFW_RELEASE) {
			self->keys[key] = false;
		}
	}
	
}

void InputManager::cursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
	auto* self = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }
	if (self->firstMouse) {
		self->lastX = xpos;
		self->lastY = ypos;
		self->firstMouse = false;
	}
	self->deltaX = xpos - self->lastX;
	self->deltaY = self->lastY - ypos; 
	self->lastX = xpos;
	self->lastY = ypos;
}

void InputManager::mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
	auto* self = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }
	if (button >= 0 && button <= GLFW_MOUSE_BUTTON_LAST) {
		if (action == GLFW_PRESS) {
			self->mouse[button] = true;
		} else if (action == GLFW_RELEASE) {
			self->mouse[button] = false;
		}
	}
}

void InputManager::scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
	auto* self = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }
	self->scrollY += yoffset;
}

bool InputManager::isKeyPressed(int key) const {
	if (key >= 0 && key <= GLFW_KEY_LAST) {
		return keys[key];
	}
	return false;
}

bool InputManager::isMouseButtonPressed(int button) const {
	if (button >= 0 && button <= GLFW_MOUSE_BUTTON_LAST) {
		return mouse[button];
	}
	return false;
}

double InputManager::getMousePosX() const {
	return lastX;
}

double InputManager::getMousePosY() const {
	return lastY;
}

glm::vec2 InputManager::getMousePosXY() const {
	return glm::vec2(lastX, lastY);
}

double InputManager::getMouseDeltaX() const {
	return deltaX;
}

double InputManager::getMouseDeltaY() const {
	return deltaY;
}

glm::vec2 InputManager::getMouseDeltaXY() const {
	return glm::vec2(deltaX, deltaY);
}

double InputManager::getScrollY() const {
	return scrollY;
}

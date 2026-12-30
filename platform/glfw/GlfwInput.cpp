#include "GlfwInput.h"

void GlfwInput::init(GLFWwindow* window) {
	glfwSetWindowUserPointer(window, this);

	glfwSetKeyCallback(window, keyCallback);
	glfwSetCursorPosCallback(window, cursorPosCallback);
	glfwSetMouseButtonCallback(window, mouseButtonCallback);
	glfwSetScrollCallback(window, scrollCallback);
}

void GlfwInput::update() {
	deltaX = 0.0;
	deltaY = 0.0;
	scrollY = 0.0;
}

void GlfwInput::packToSnapshot(InputSnapshot& out) const {
	out.time = static_cast<float>(glfwGetTime());
	out.mousePos = getMousePosXY();
	out.mouseDelta = getMouseDeltaXY();
	out.scrollY = static_cast<float>(scrollY);
	out.leftMouseHeld = isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT);
	out.rightMouseHeld = isMouseButtonPressed(GLFW_MOUSE_BUTTON_RIGHT);
	out.middleMouseHeld = isMouseButtonPressed(GLFW_MOUSE_BUTTON_MIDDLE);
	out.recenterPressed = isKeyPressed(GLFW_KEY_R);

	out.requestedModeKey = 0;
	if (isKeyPressed(GLFW_KEY_1)) out.requestedModeKey = 1;
	else if (isKeyPressed(GLFW_KEY_2)) out.requestedModeKey = 2;
	else if (isKeyPressed(GLFW_KEY_3)) out.requestedModeKey = 3;
	else if (isKeyPressed(GLFW_KEY_4)) out.requestedModeKey = 4;
	else if (isKeyPressed(GLFW_KEY_5)) out.requestedModeKey = 5;
	else if (isKeyPressed(GLFW_KEY_6)) out.requestedModeKey = 6;

	out.moveForward = isKeyPressed(GLFW_KEY_W);
	out.moveBackward = isKeyPressed(GLFW_KEY_S);
	out.moveRight = isKeyPressed(GLFW_KEY_D);
	out.moveLeft = isKeyPressed(GLFW_KEY_A);
	out.moveUp = isKeyPressed(GLFW_KEY_SPACE);
	out.moveDown = isKeyPressed(GLFW_KEY_LEFT_CONTROL);
	out.sprintHeld = isKeyPressed(GLFW_KEY_LEFT_SHIFT);
}

void GlfwInput::keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
	auto* self = static_cast<GlfwInput*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }

	if (key >= 0 && key <= GLFW_KEY_LAST) {
		if (action == GLFW_PRESS) {
			self->keys[key] = true;
		} else if (action == GLFW_RELEASE) {
			self->keys[key] = false;
		}
	}
	
}

void GlfwInput::cursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
	auto* self = static_cast<GlfwInput*>(glfwGetWindowUserPointer(window));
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

void GlfwInput::mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
	auto* self = static_cast<GlfwInput*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }
	if (button >= 0 && button <= GLFW_MOUSE_BUTTON_LAST) {
		if (action == GLFW_PRESS) {
			self->mouse[button] = true;
		} else if (action == GLFW_RELEASE) {
			self->mouse[button] = false;
		}
	}
}

void GlfwInput::scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
	auto* self = static_cast<GlfwInput*>(glfwGetWindowUserPointer(window));
	if (!self) { return; }
	self->scrollY += yoffset;
}

bool GlfwInput::isKeyPressed(int key) const {
	if (key >= 0 && key <= GLFW_KEY_LAST) {
		return keys[key];
	}
	return false;
}

bool GlfwInput::isMouseButtonPressed(int button) const {
	if (button >= 0 && button <= GLFW_MOUSE_BUTTON_LAST) {
		return mouse[button];
	}
	return false;
}

double GlfwInput::getMousePosX() const {
	return lastX;
}

double GlfwInput::getMousePosY() const {
	return lastY;
}

glm::vec2 GlfwInput::getMousePosXY() const {
	return glm::vec2(lastX, lastY);
}

double GlfwInput::getMouseDeltaX() const {
	return deltaX;
}

double GlfwInput::getMouseDeltaY() const {
	return deltaY;
}

glm::vec2 GlfwInput::getMouseDeltaXY() const {
	return glm::vec2(deltaX, deltaY);
}

double GlfwInput::getScrollY() const {
	return scrollY;
}

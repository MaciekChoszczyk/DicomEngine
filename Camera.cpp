#include "Camera.h"

FlyCamera::FlyCamera(glm::vec3 position, float yaw, float pitch) {
	this->position = position;
	this->yaw = yaw;
	this->pitch = pitch;

	this->worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
	updateCameraVectors();
}

glm::mat4 FlyCamera::getViewMatrix() const {
	return glm::lookAt(position, position + front, up);
}

glm::vec3 FlyCamera::getPosition() const {
	return position;
}

void FlyCamera::update(const InputManager& input, float deltaTime) {
	float xoffset = static_cast<float>(input.getMouseDeltaX()) * mouseSensitivity;
	float yoffset = static_cast<float>(input.getMouseDeltaY()) * mouseSensitivity;

	yaw += xoffset;
	pitch += yoffset;

	if (pitch > 89.0f)  pitch = 89.0f;
	if (pitch < -89.0f) pitch = -89.0f;

	float speed = movementSpeed;
	if (input.isKeyPressed(GLFW_KEY_LEFT_SHIFT)) {
		speed *= 2.5f;
	}
	float velocity = speed * deltaTime;

	if (input.isKeyPressed(GLFW_KEY_W)) position += front * velocity;
	if (input.isKeyPressed(GLFW_KEY_S)) position -= front * velocity;
	if (input.isKeyPressed(GLFW_KEY_D)) position += right * velocity;
	if (input.isKeyPressed(GLFW_KEY_A)) position -= right * velocity;
	if (input.isKeyPressed(GLFW_KEY_SPACE)) position += up * velocity;
	if (input.isKeyPressed(GLFW_KEY_LEFT_CONTROL)) position -= up * velocity;

	updateCameraVectors();
}

void FlyCamera::updateCameraVectors() {
	glm::vec3 direction;
	direction.x = std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch));
	direction.y = std::sin(glm::radians(pitch));
	direction.z = std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch));

	front = glm::normalize(direction);
	right = glm::normalize(glm::cross(front, worldUp));
	up = glm::normalize(glm::cross(right, front));
}
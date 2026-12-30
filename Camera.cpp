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

void FlyCamera::update(const InputSnapshot& input, float deltaTime) {
	float xoffset = input.mouseDelta.x * mouseSensitivity;
	float yoffset = input.mouseDelta.y * mouseSensitivity;

	yaw += xoffset;
	pitch += yoffset;

	if (pitch > 89.0f)  pitch = 89.0f;
	if (pitch < -89.0f) pitch = -89.0f;

	float speed = movementSpeed;
	if (input.sprintHeld) {
		speed *= 2.5f;
	}
	float velocity = speed * deltaTime;

	if (input.moveForward)  position += front * velocity;
	if (input.moveBackward) position -= front * velocity;
	if (input.moveRight)    position += right * velocity;
	if (input.moveLeft)     position -= right * velocity;
	if (input.moveUp)       position += up * velocity;
	if (input.moveDown)     position -= up * velocity;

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

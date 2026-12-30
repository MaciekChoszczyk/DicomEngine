#pragma once

#include "input/InputSnapshot.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

class Camera {
public:
	Camera() = default;
	virtual ~Camera() = default;

	virtual glm::mat4 getViewMatrix() const = 0;
	virtual glm::vec3 getPosition() const = 0;

	virtual void update(const InputSnapshot& input, float deltaTime) = 0;
};

class FlyCamera : public Camera {
public:
	FlyCamera(glm::vec3 position = glm::vec3(0.0f, 0.0f, 2.0f), float yaw = -90.0f, float pitch = 0.0f);

	glm::mat4 getViewMatrix() const override;
	glm::vec3 getPosition() const override;

	void update(const InputSnapshot& input, float deltaTime) override;

private:
	glm::vec3 position;
	glm::vec3 front;
	glm::vec3 up;
	glm::vec3 right;
	glm::vec3 worldUp;

	float yaw;
	float pitch;

	float movementSpeed = 0.25f;
	float mouseSensitivity = 0.1f;

	void updateCameraVectors();
};

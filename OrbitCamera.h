#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

class OrbitCamera {
public:
    OrbitCamera(glm::vec3 target = glm::vec3(0.5f), float distance = 1.2f)
        : target(target), distance(distance) {
    }

    void setTarget(glm::vec3 newTarget) {
        target = newTarget;
    }

    void onMouseMove(float deltaX, float deltaY) {
        yaw += deltaX * sensitivity;
        pitch += deltaY * sensitivity;

        const float maxPitch = glm::radians(89.0f);
        pitch = glm::clamp(pitch, -maxPitch, maxPitch);
    }

    void onZoom(float delta) {
        distance = std::max(minDistance, distance - delta);
    }

    glm::vec3 getEyePosition() const {
        glm::vec3 eye;
        eye.x = target.x + distance * cos(pitch) * sin(yaw);
        eye.y = target.y + distance * sin(pitch);
        eye.z = target.z + distance * cos(pitch) * cos(yaw);
        return eye;
    }

    glm::mat4 getInvViewProj(float aspectRatio) const {
        glm::vec3 eye = getEyePosition();
        glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, -1.0f, 0.0f));

        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspectRatio, 0.01f, 100.0f);
        proj[1][1] *= -1.0f; // Vulkan y axis swap

        return glm::inverse(proj * view);
    }

private:
    glm::vec3 target{ 0.5f, 0.5f, 0.5f };
    float distance = 2.0f;
    float minDistance = 0.6f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float sensitivity = 0.005f;
};
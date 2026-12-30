#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct HandSnapshot {
    bool      isActive = false;
    bool      isPoseValid = false;
    glm::vec3 position{ 0.0f };
    glm::quat orientation{ 1.0f, 0.0f, 0.0f, 0.0f };
    float     squeeze = 0.0f;
    float     trigger = 0.0f;
    glm::vec2 thumbstick{ 0.0f };
    bool      thumbstickClick = false;
};

struct InputSnapshot {
    float time = 0.0f;

    // GLFW
    glm::vec2 mousePos{ 0.0f };
    glm::vec2 mouseDelta{ 0.0f };
    float     scrollY = 0.0f;
    bool      leftMouseHeld = false;
    bool      rightMouseHeld = false;
    bool      middleMouseHeld = false;
    bool      blockMouse = false;
    bool      recenterPressed = false;
    int       requestedModeKey = 0;

    bool      moveForward = false;
    bool      moveBackward = false;
    bool      moveLeft = false;
    bool      moveRight = false;
    bool      moveUp = false;
    bool      moveDown = false;
    bool      sprintHeld = false;

    // OpenXR 
    bool         xrActive = false;
    HandSnapshot hands[2]{};
    glm::vec3    headPos{ 0.0f };
    glm::quat    headOrientation{ 1.0f, 0.0f, 0.0f, 0.0f };
    float        ipdMeters = 0.0f;

    // haptics (not implemented Atomic-dubble-buffer)
    bool      hapticActive = false;
    glm::vec3 toolPos{ 0.0f };
    glm::quat toolOrientation{ 1.0f, 0.0f, 0.0f, 0.0f };
};
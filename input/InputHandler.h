#pragma once

#include "platform/glfw/GlfwInput.h"
#include "Camera.h"
#include "VulkanTypes.h"

#include <optional>

struct FrameState {
    float time = 0.0f;
    float deltaTime = 0.0f;
    bool isCameraMoving = false;
    std::optional<RenderMode> requestedRenderMode = std::nullopt;
    bool resetAccumulation = false;
};

class InputHandler {
public:
    InputHandler() = default;
    ~InputHandler() = default;

    FrameState update(const GlfwInput& input, Camera& camera, bool blockMouse = false);

private:
    float lastFrameTime = 0.0f;
};
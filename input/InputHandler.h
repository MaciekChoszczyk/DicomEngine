#pragma once

#include "input/InputSnapshot.h"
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

    FrameState update(const InputSnapshot& input, Camera& camera);

private:
    float lastFrameTime = 0.0f;
};
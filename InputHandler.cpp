#include "InputHandler.h"

FrameState InputHandler::update(const InputManager& input, Camera& camera, bool blockMouse) {
    FrameState state{};

    state.time = static_cast<float>(glfwGetTime());
    state.deltaTime = state.time - lastFrameTime;
    lastFrameTime = state.time;

    if (!blockMouse && input.isMouseButtonPressed(GLFW_MOUSE_BUTTON_RIGHT)) {
        state.isCameraMoving = true;
        camera.update(input, state.deltaTime);
    }

    if (input.isKeyPressed(GLFW_KEY_1)) {
        state.requestedRenderMode = RenderMode::PathTrace;
        state.resetAccumulation = true;
    } else if (input.isKeyPressed(GLFW_KEY_2)) {
        state.requestedRenderMode = RenderMode::Dvr;
    } else if (input.isKeyPressed(GLFW_KEY_3)) {
        state.requestedRenderMode = RenderMode::Mip;
    } else if (input.isKeyPressed(GLFW_KEY_4)) {
        state.requestedRenderMode = RenderMode::CudaMip;
    } else if (input.isKeyPressed(GLFW_KEY_5)) {
        state.requestedRenderMode = RenderMode::CudaDvr;
        state.resetAccumulation = true;
    } else if (input.isKeyPressed(GLFW_KEY_6)) {
        state.requestedRenderMode = RenderMode::CudaPathTrace;
        state.resetAccumulation = true;
    }

    return state;
}
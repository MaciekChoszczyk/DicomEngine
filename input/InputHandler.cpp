#include "input/InputHandler.h"

FrameState InputHandler::update(const InputSnapshot& input, Camera& camera) {
    FrameState state{};

    state.time = input.time;
    state.deltaTime = state.time - lastFrameTime;
    lastFrameTime = state.time;

    if (!input.blockMouse && input.rightMouseHeld) {
        state.isCameraMoving = true;
        camera.update(input, state.deltaTime);
    }

    switch (input.requestedModeKey) {
    case 1:
        state.requestedRenderMode = RenderMode::PathTrace;
        state.resetAccumulation = true;
        break;
    case 2:
        state.requestedRenderMode = RenderMode::Dvr;
        break;
    case 3:
        state.requestedRenderMode = RenderMode::Mip;
        break;
    case 4:
        state.requestedRenderMode = RenderMode::CudaMip;
        break;
    case 5:
        state.requestedRenderMode = RenderMode::CudaDvr;
        state.resetAccumulation = true;
        break;
    case 6:
        state.requestedRenderMode = RenderMode::CudaPathTrace;
        state.resetAccumulation = true;
        break;
    default:
        break;
    }

    return state;
}
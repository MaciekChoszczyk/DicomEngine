#pragma once

#include "input/InputSnapshot.h"
#include <openxr/openxr.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>

struct XrControllerState {
	bool isActive = false;
	bool isPoseValid = false;
	glm::vec3 position{ 0.0f };
	glm::quat orientation{ 1.0f, 0.0f, 0.0f, 0.0f };
	float squeeze = 0.0f; 
	float trigger = 0.0f; 
	glm::vec2 thumbstick{ 0.0f }; // x,y = thumbstick axes
	bool thumbstickClick = false;
	glm::mat4 toMatrix() const;
};

class OpenXRInput {
public:
	OpenXRInput() = default;
	~OpenXRInput();

	OpenXRInput(const OpenXRInput&) = delete;
	OpenXRInput& operator=(const OpenXRInput&) = delete;

	bool Initialize(XrInstance instance, XrSession session, XrSpace referenceSpace);
	void Shutdown();
	void Update(XrTime predictedDisplayTime);

	void packToSnapshot(InputSnapshot& out) const;

	const std::array<XrControllerState, 2>& GetControllerStates() const { return controllerStates; }

private:
	XrInstance instance = XR_NULL_HANDLE;
	XrSession session = XR_NULL_HANDLE;
	XrSpace referenceSpace = XR_NULL_HANDLE;

	XrActionSet actionSet = XR_NULL_HANDLE;
	XrAction handPoseAction = XR_NULL_HANDLE;
	XrAction gripAction = XR_NULL_HANDLE;
	XrAction triggerAction = XR_NULL_HANDLE;
	XrAction thumbstickAction = XR_NULL_HANDLE;
	XrAction thumbstickClickAction = XR_NULL_HANDLE;

	std::array<XrPath, 2> handPaths{ XR_NULL_PATH, XR_NULL_PATH };
	std::array<XrSpace, 2> handSpaces{ XR_NULL_HANDLE, XR_NULL_HANDLE };
	std::array<XrControllerState, 2> controllerStates{};
	
};
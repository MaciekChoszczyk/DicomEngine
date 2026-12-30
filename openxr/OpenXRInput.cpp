#include "OpenXRInput.h"

#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <vector>
#include <cstring>

glm::mat4 XrControllerState::toMatrix() const {
    return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(orientation);
}

OpenXRInput::~OpenXRInput() {
    Shutdown();
}

void OpenXRInput::Shutdown() {
    for (auto& space : handSpaces) {
        if (space != XR_NULL_HANDLE) {
            xrDestroySpace(space);
            space = XR_NULL_HANDLE;
        }
    }
    if (actionSet != XR_NULL_HANDLE) {
        xrDestroyActionSet(actionSet);
        actionSet = XR_NULL_HANDLE;
    }

    handPoseAction = XR_NULL_HANDLE;
    gripAction = XR_NULL_HANDLE;
    triggerAction = XR_NULL_HANDLE;
    thumbstickAction = XR_NULL_HANDLE;
    thumbstickClickAction = XR_NULL_HANDLE;
    handPaths = { XR_NULL_PATH, XR_NULL_PATH };
    controllerStates = {};

    instance = XR_NULL_HANDLE;
    session = XR_NULL_HANDLE;
    referenceSpace = XR_NULL_HANDLE;
}

bool OpenXRInput::Initialize(XrInstance xrInstance, XrSession xrSession, XrSpace refSpace) {
    if (xrInstance == XR_NULL_HANDLE || xrSession == XR_NULL_HANDLE || refSpace == XR_NULL_HANDLE) {
        return false;
    }

    Shutdown();
    instance = xrInstance;
    session = xrSession;
    referenceSpace = refSpace;

    if (XR_FAILED(xrStringToPath(instance, "/user/hand/left", &handPaths[0])) ||
        XR_FAILED(xrStringToPath(instance, "/user/hand/right", &handPaths[1]))) {
        std::cerr << "[OpenXRInput] Failed to create hand paths.\n";
        return false;
    }

    
    XrActionSetCreateInfo actionSetInfo{ XR_TYPE_ACTION_SET_CREATE_INFO };
    std::strcpy(actionSetInfo.actionSetName, "dicom_vr_actions");
    std::strcpy(actionSetInfo.localizedActionSetName, "DicomEngine VR Actions");
    actionSetInfo.priority = 0;

    XrResult res = xrCreateActionSet(instance, &actionSetInfo, &actionSet);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXRInput] xrCreateActionSet failed! Code: " << res << "\n";
        return false;
    }

    
    auto createAction = [&](const char* name, const char* localized, XrActionType type, XrAction& outAction) {
        XrActionCreateInfo info{ XR_TYPE_ACTION_CREATE_INFO };
        info.actionType = type;
        std::strcpy(info.actionName, name);
        std::strcpy(info.localizedActionName, localized);
        info.countSubactionPaths = static_cast<uint32_t>(handPaths.size());
        info.subactionPaths = handPaths.data();
        XrResult r = xrCreateAction(actionSet, &info, &outAction);
        if (XR_FAILED(r)) {
            std::cerr << "[OpenXRInput] xrCreateAction(" << name << ") failed! Code: " << r << "\n";
            return false;
        }
        return true;
        };

    if (!createAction("hand_pose", "Hand Pose", XR_ACTION_TYPE_POSE_INPUT, handPoseAction) ||
        !createAction("squeeze", "Squeeze", XR_ACTION_TYPE_FLOAT_INPUT, gripAction) ||
        !createAction("trigger", "Trigger", XR_ACTION_TYPE_FLOAT_INPUT, triggerAction) ||
        !createAction("thumbstick", "Thumbstick", XR_ACTION_TYPE_VECTOR2F_INPUT, thumbstickAction) ||
        !createAction("thumbstick_click", "Thumbstick Click", XR_ACTION_TYPE_BOOLEAN_INPUT, thumbstickClickAction)) {
        Shutdown();
        return false;
    }

    auto makeBinding = [&](XrAction action, const char* pathStr) {
        XrPath path = XR_NULL_PATH;
        xrStringToPath(instance, pathStr, &path);
        return XrActionSuggestedBinding{ action, path };
        };

    // 3. oculus bindings

    XrPath touchProfile = XR_NULL_PATH;
    xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller", &touchProfile);

    std::vector<XrActionSuggestedBinding> touchBindings = {
        makeBinding(handPoseAction,        "/user/hand/left/input/grip/pose"),
        makeBinding(handPoseAction,        "/user/hand/right/input/grip/pose"),
        makeBinding(gripAction,            "/user/hand/left/input/squeeze/value"),
        makeBinding(gripAction,            "/user/hand/right/input/squeeze/value"),
        makeBinding(triggerAction,         "/user/hand/left/input/trigger/value"),
        makeBinding(triggerAction,         "/user/hand/right/input/trigger/value"),
        makeBinding(thumbstickAction,      "/user/hand/left/input/thumbstick"),
        makeBinding(thumbstickAction,      "/user/hand/right/input/thumbstick"),
        makeBinding(thumbstickClickAction, "/user/hand/left/input/thumbstick/click"),
        makeBinding(thumbstickClickAction, "/user/hand/right/input/thumbstick/click"),
    };

    XrInteractionProfileSuggestedBinding touchSuggested{ XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
    touchSuggested.interactionProfile = touchProfile;
    touchSuggested.countSuggestedBindings = static_cast<uint32_t>(touchBindings.size());
    touchSuggested.suggestedBindings = touchBindings.data();
    res = xrSuggestInteractionProfileBindings(instance, &touchSuggested);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXRInput] Oculus Touch bindings rejected (code: " << res << ").\n";
    }

    // 3. htc 3 bindings
    XrPath focus3Profile = XR_NULL_PATH;
    xrStringToPath(instance, "/interaction_profiles/htc/vive_focus3_controller", &focus3Profile);

    std::vector<XrActionSuggestedBinding> focus3Bindings = {
        makeBinding(handPoseAction,        "/user/hand/left/input/grip/pose"),
        makeBinding(handPoseAction,        "/user/hand/right/input/grip/pose"),
        makeBinding(gripAction,            "/user/hand/left/input/squeeze/value"),
        makeBinding(gripAction,            "/user/hand/right/input/squeeze/value"),
        makeBinding(triggerAction,         "/user/hand/left/input/trigger/value"),
        makeBinding(triggerAction,         "/user/hand/right/input/trigger/value"),
        makeBinding(thumbstickAction,      "/user/hand/left/input/thumbstick"),
        makeBinding(thumbstickAction,      "/user/hand/right/input/thumbstick"),
        makeBinding(thumbstickClickAction, "/user/hand/left/input/thumbstick/click"),
        makeBinding(thumbstickClickAction, "/user/hand/right/input/thumbstick/click"),
    };

    XrInteractionProfileSuggestedBinding suggested{ XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
    suggested.interactionProfile = focus3Profile;
    suggested.countSuggestedBindings = static_cast<uint32_t>(focus3Bindings.size());
    suggested.suggestedBindings = focus3Bindings.data();
    res = xrSuggestInteractionProfileBindings(instance, &suggested);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXRInput] Focus 3 bindings rejected (code: " << res << ").\n";
    }

    // Fallback
    XrPath simpleProfile = XR_NULL_PATH;
    xrStringToPath(instance, "/interaction_profiles/khr/simple_controller", &simpleProfile);
    std::vector<XrActionSuggestedBinding> simpleBindings = {
        makeBinding(handPoseAction, "/user/hand/left/input/grip/pose"),
        makeBinding(handPoseAction, "/user/hand/right/input/grip/pose"),
        makeBinding(triggerAction,  "/user/hand/left/input/select/click"),
        makeBinding(triggerAction,  "/user/hand/right/input/select/click"),
    };
    suggested.interactionProfile = simpleProfile;
    suggested.countSuggestedBindings = static_cast<uint32_t>(simpleBindings.size());
    suggested.suggestedBindings = simpleBindings.data();
    xrSuggestInteractionProfileBindings(instance, &suggested);

    
    for (size_t i = 0; i < 2; i++) {
        XrActionSpaceCreateInfo spaceInfo{ XR_TYPE_ACTION_SPACE_CREATE_INFO };
        spaceInfo.action = handPoseAction;
        spaceInfo.subactionPath = handPaths[i];
        spaceInfo.poseInActionSpace.orientation = { 0.0f, 0.0f, 0.0f, 1.0f };
        spaceInfo.poseInActionSpace.position = { 0.0f, 0.0f, 0.0f };

        res = xrCreateActionSpace(session, &spaceInfo, &handSpaces[i]);
        if (XR_FAILED(res)) {
            std::cerr << "[OpenXRInput] xrCreateActionSpace failed for hand " << i << "! Code: " << res << "\n";
            Shutdown();
            return false;
        }
    }

    
    XrSessionActionSetsAttachInfo attachInfo{ XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    attachInfo.countActionSets = 1;
    attachInfo.actionSets = &actionSet;
    res = xrAttachSessionActionSets(session, &attachInfo);
    if (XR_FAILED(res)) {
        std::cerr << "[OpenXRInput] xrAttachSessionActionSets failed! Code: " << res << "\n";
        Shutdown();
        return false;
    }

    std::cout << "[OpenXRInput] Controllers initialized (ActionSet attached).\n";
    return true;
}

void OpenXRInput::Update(XrTime predictedDisplayTime) {
    if (session == XR_NULL_HANDLE || actionSet == XR_NULL_HANDLE) return;

    XrActiveActionSet activeActionSet{};
    activeActionSet.actionSet = actionSet;
    activeActionSet.subactionPath = XR_NULL_PATH;

    XrActionsSyncInfo syncInfo{ XR_TYPE_ACTIONS_SYNC_INFO };
    syncInfo.countActiveActionSets = 1;
    syncInfo.activeActionSets = &activeActionSet;

    if (XR_FAILED(xrSyncActions(session, &syncInfo))) {
        return;
    }

    for (size_t i = 0; i < 2; i++) {
        XrControllerState& state = controllerStates[i];
        state = {};

        // Squeeze (grip)
        XrActionStateGetInfo getInfo{ XR_TYPE_ACTION_STATE_GET_INFO };
        getInfo.subactionPath = handPaths[i];

        getInfo.action = gripAction;
        XrActionStateFloat floatState{ XR_TYPE_ACTION_STATE_FLOAT };
        if (XR_SUCCEEDED(xrGetActionStateFloat(session, &getInfo, &floatState)) && floatState.isActive) {
            state.squeeze = floatState.currentState;
            state.isActive = true;
        }

        // Trigger
        getInfo.action = triggerAction;
        floatState = { XR_TYPE_ACTION_STATE_FLOAT };
        if (XR_SUCCEEDED(xrGetActionStateFloat(session, &getInfo, &floatState)) && floatState.isActive) {
            state.trigger = floatState.currentState;
            state.isActive = true;
        }

        // Thumbstick (x, y)
        getInfo.action = thumbstickAction;
        XrActionStateVector2f vec2State{ XR_TYPE_ACTION_STATE_VECTOR2F };
        if (XR_SUCCEEDED(xrGetActionStateVector2f(session, &getInfo, &vec2State)) && vec2State.isActive) {
            state.thumbstick = { vec2State.currentState.x, vec2State.currentState.y };
            state.isActive = true;
        }

        // Thumbstick click
        getInfo.action = thumbstickClickAction;
        XrActionStateBoolean boolState{ XR_TYPE_ACTION_STATE_BOOLEAN };
        if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &getInfo, &boolState)) && boolState.isActive) {
            state.thumbstickClick = (boolState.currentState == XR_TRUE);
            state.isActive = true;
        }

        // Pose in referenceSpace
        XrSpaceLocation location{ XR_TYPE_SPACE_LOCATION };
        if (XR_SUCCEEDED(xrLocateSpace(handSpaces[i], referenceSpace, predictedDisplayTime, &location))) {
            bool posValid = (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
            bool oriValid = (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0;
            if (posValid && oriValid) {
                state.isPoseValid = true;
                state.isActive = true;
                state.position = { location.pose.position.x, location.pose.position.y, location.pose.position.z };
                // Warning: GLM quat (w, x, y, z) vs openxr quat x, y, z, w
                state.orientation = glm::quat(
                    location.pose.orientation.w,
                    location.pose.orientation.x,
                    location.pose.orientation.y,
                    location.pose.orientation.z
                );
            }
        }
    }
}

void OpenXRInput::packToSnapshot(InputSnapshot& out) const {
    out.xrActive = true;
    for (size_t i = 0; i < 2; ++i) {
        const auto& src = controllerStates[i];
        auto& dst = out.hands[i];
        dst.isActive = src.isActive;
        dst.isPoseValid = src.isPoseValid;
        dst.position = src.position;
        dst.orientation = src.orientation;
        dst.squeeze = src.squeeze;
        dst.trigger = src.trigger;
        dst.thumbstick = src.thumbstick;
        dst.thumbstickClick = src.thumbstickClick;
    }
}

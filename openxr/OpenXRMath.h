#pragma once

#include <openxr/openxr.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

namespace OpenXRMath {

    inline glm::mat4 createProjectionMatrix(const XrFovf& fov, float nearZ = 0.002f, float farZ = 100.0f) {
        const float tanLeft = std::tan(fov.angleLeft);
        const float tanRight = std::tan(fov.angleRight);
        const float tanDown = std::tan(fov.angleDown);
        const float tanUp = std::tan(fov.angleUp);

        const float tanWidth = tanRight - tanLeft;
        const float tanHeight = tanUp - tanDown;

        glm::mat4 result(0.0f);
        result[0][0] = 2.0f / tanWidth;
        result[2][0] = (tanRight + tanLeft) / tanWidth;

        // Vulkan clip space: depth [0, 1], flipped Y matching proj[1][1] *= -1.0f
        result[1][1] = -2.0f / tanHeight;
        result[2][1] = -(tanUp + tanDown) / tanHeight;

        result[2][2] = -farZ / (farZ - nearZ);
        result[3][2] = -(farZ * nearZ) / (farZ - nearZ);
        result[2][3] = -1.0f;

        return result;
    }

    inline glm::mat4 createViewMatrix(const XrPosef& pose) {
        glm::quat q(pose.orientation.w, pose.orientation.x, pose.orientation.y, pose.orientation.z);
        glm::vec3 pos(pose.position.x, pose.position.y, pose.position.z);

        glm::mat4 rot = glm::mat4_cast(q);
        glm::mat4 trans = glm::translate(glm::mat4(1.0f), pos);
        glm::mat4 headToWorld = trans * rot;

        return glm::inverse(headToWorld);
    }

} 
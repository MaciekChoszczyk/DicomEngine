#ifndef VULKAN_TYPES_H
#define VULKAN_TYPES_H

#include <glm/glm.hpp>

struct WindowingPushConstant {
    glm::mat4 invViewProj; // 64 bytes
    glm::mat4 prevViewProj; // 64 bytes

	glm::vec4 cameraPos; // 16 bytes

    glm::vec4 volumeScale; // 16 bytes

    float windowCenter; // 4 bytes
    float windowWidth; // 4 bytes
    float rescaleSlope; // 4 bytes
    float rescaleIntercept; // 4 bytes

    float time; // 4
    uint32_t frameIndex; // 4
    uint32_t renderMode; // 4
    float padding[14]; // 120
    // 
};

#endif 
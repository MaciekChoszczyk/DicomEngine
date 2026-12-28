#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>
#include <optional>
#include <filesystem>

enum class RenderMode {
    Mip = 0,
    Dvr = 1,
    PathTrace = 2,
    CudaMip = 3,
    CudaDvr = 4,
    CudaPathTrace = 5,
    Count = 6,
};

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
    uint32_t clipFlags; // 4
    glm::vec4 clipOffsets; // 16
    float morphFactor;

    float padding[3]; // 12
    glm::vec4 clipPlanePos;  
    glm::vec4 clipPlaneNormal;

    // 
};

struct TFControlPoint {
    float x; // HU axis
    float y; // opacity axis
    glm::vec3 color; // rgb 0.0 - 1.0
};

struct UIState {
    float currentFPS = 0.0f;
    uint32_t sampleCount = 0;
    WindowingPushConstant pushConstants{};

	bool windowingChanged = false;
    bool tfChanged = false;

    std::vector<float> huHistogram;
    float histMinHU = -1024.0f;
    float histMaxHU = 3072.0f;
    std::optional<std::filesystem::path> requestedVolumePath = std::nullopt;
    bool isLoadingVolume = false;
};
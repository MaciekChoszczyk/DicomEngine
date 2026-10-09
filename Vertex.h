#pragma once

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <vector>
#include <array>


struct Vertex {
	glm::vec2 position;
	glm::vec2 texCoord;

    static VkVertexInputBindingDescription getBindingDescription() {
        VkVertexInputBindingDescription bindingDescription{};
        bindingDescription.binding = 0;
        bindingDescription.stride = sizeof(Vertex);
        bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        return bindingDescription;
    }

    static std::array<VkVertexInputAttributeDescription, 2> getAttributeDescriptions() {
        std::array<VkVertexInputAttributeDescription, 2> attributeDescriptions{};

        attributeDescriptions[0].binding = 0;
        attributeDescriptions[0].location = 0;
        attributeDescriptions[0].format = VK_FORMAT_R32G32_SFLOAT;
        attributeDescriptions[0].offset = offsetof(Vertex, position);

        attributeDescriptions[1].binding = 0;
        attributeDescriptions[1].location = 1;
        attributeDescriptions[1].format = VK_FORMAT_R32G32_SFLOAT;
        attributeDescriptions[1].offset = offsetof(Vertex, texCoord);

        return attributeDescriptions;
    }
};

const std::vector<Vertex> quadVertices = {
    {{-0.9f, -0.9f}, {0.0f, 0.0f}}, // Lewy górny
    {{ 0.9f, -0.9f}, {1.0f, 0.0f}}, // Prawy górny
    {{ 0.8f,  0.9f}, {1.0f, 1.0f}}, // Prawy dolny
    {{-0.9f,  0.9f}, {0.0f, 1.0f}}  // Lewy dolny
};

const std::vector<uint16_t> quadIndices = {
    0, 1, 2,
    2, 3, 0
};
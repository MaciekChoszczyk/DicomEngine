#pragma once

#include "VulkanDevice.h"
#include "VolumeTexture3D.h"
#include "DicomLoader.h"
#include "cuda/CudaResources.h"

#include <glm/glm.hpp>
#include <filesystem>
#include <memory>
#include <vector>
#include <optional>

class VolumeScene {
public:
    static std::unique_ptr<VolumeScene> loadFromPath(
        VulkanDevice& device,
        CudaResources* cudaResources,
        const std::filesystem::path& path
    );

    static std::unique_ptr<VolumeScene> createEmpty(
        VulkanDevice& device,
        CudaResources* cudaResources
    );

    ~VolumeScene() = default;

    VolumeScene(const VolumeScene&) = delete;
    VolumeScene& operator=(const VolumeScene&) = delete;

    VkImageView getImageView() const { return texture->getImageView(); }
    VkSampler getSampler() const { return texture->getSampler(); }

    const std::vector<float>& getHistogram() const { return histogram; }
    glm::vec4 getVolumeScale() const { return volumeScale; }
    float getPhysicalMaxSizeMeters() const { return physicalMaxSizeMeters; }
    float getRescaleSlope() const { return rescaleSlope; }
    float getRescaleIntercept() const { return rescaleIntercept; }

    struct PreparedData {
        DicomLoader::VolumeData volumeData;
        std::vector<float> histogram;
    };

    static std::optional<PreparedData> prepareFromPath(const std::filesystem::path& path);

    static std::unique_ptr<VolumeScene> fromPreparedData(
        VulkanDevice& device,
        CudaResources* cudaResources,
        const PreparedData& prepared
    );

private:
    VolumeScene(
        VulkanDevice& device,
        CudaResources* cudaResources,
        const DicomLoader::VolumeData& data
    );

    std::unique_ptr<VolumeTexture3D> texture;
    std::vector<float> histogram;
    glm::vec4 volumeScale{ 1.0f };
    float physicalMaxSizeMeters = 0.30f;
    float rescaleSlope = 1.0f;
    float rescaleIntercept = 0.0f;
};
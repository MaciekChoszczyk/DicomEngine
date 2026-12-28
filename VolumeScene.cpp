#include "VolumeScene.h"

#include <algorithm>
#include <iostream>
#include <cstdint>

VolumeScene::VolumeScene(
    VulkanDevice& device,
    CudaResources* cudaResources,
    const DicomLoader::VolumeData& data
) {
    
    rescaleSlope = static_cast<float>(data.rescaleSlope);
    rescaleIntercept = static_cast<float>(data.rescaleIntercept);

    float sizeX = data.width * static_cast<float>(data.spacingX);
    float sizeY = data.height * static_cast<float>(data.spacingY);
    float sizeZ = data.depth * static_cast<float>(data.spacingZ);
    float maxSize = std::max({ sizeX, sizeY, sizeZ, 0.0001f });

    physicalMaxSizeMeters = maxSize * 0.001f;

    std::cout << "[VolumeScene] Physical size: "
        << sizeX << " x " << sizeY << " x " << sizeZ << " mm "
        << "(max = " << physicalMaxSizeMeters << " m)\n";

    volumeScale = glm::vec4(
        sizeX / maxSize,
        sizeY / maxSize,
        sizeZ / maxSize,
        1.0f
    );

    texture = std::make_unique<VolumeTexture3D>(device, data, cudaResources);
}

std::unique_ptr<VolumeScene> VolumeScene::loadFromPath(
    VulkanDevice& device,
    CudaResources* cudaResources,
    const std::filesystem::path& path
) {
    DicomLoader::VolumeData volumeData;
    if (!DicomLoader::LoadAuto(path, volumeData)) {
        return nullptr;
    }

    std::cout << "[VolumeScene] Loaded: " << path.filename().string()
        << " | Slope: " << volumeData.rescaleSlope
        << " | Intercept: " << volumeData.rescaleIntercept << "\n";

    return std::unique_ptr<VolumeScene>(new VolumeScene(device, cudaResources, volumeData));
}

std::unique_ptr<VolumeScene> VolumeScene::createEmpty(
    VulkanDevice& device,
    CudaResources* cudaResources
) {
    DicomLoader::VolumeData dummy;
    dummy.width = 1;
    dummy.height = 1;
    dummy.depth = 1;
    dummy.rescaleSlope = 1.0;
    dummy.rescaleIntercept = 0.0;
    dummy.spacingX = 1.0;
    dummy.spacingY = 1.0;
    dummy.spacingZ = 1.0;

    // 1 woksel (2 bajty R16) o wartosci -1000 HU (czyste powietrze)
    int16_t airHU = -1000;
    dummy.pixelData.resize(sizeof(int16_t));
    std::memcpy(dummy.pixelData.data(), &airHU, sizeof(int16_t));

    return std::unique_ptr<VolumeScene>(new VolumeScene(device, cudaResources, dummy));
}

std::optional<VolumeScene::PreparedData> VolumeScene::prepareFromPath(const std::filesystem::path& path) {
    PreparedData prepared;
    if (!DicomLoader::LoadAuto(path, prepared.volumeData)) {
        return std::nullopt;
    }

    prepared.histogram = prepared.volumeData.computeHistogram(1024);

    std::cout << "[VolumeScene] Prepared on worker thread: " << path.filename().string()
        << " | Slope: " << prepared.volumeData.rescaleSlope
        << " | Intercept: " << prepared.volumeData.rescaleIntercept << "\n";

    return prepared;
}

std::unique_ptr<VolumeScene> VolumeScene::fromPreparedData(
    VulkanDevice& device,
    CudaResources* cudaResources,
    const PreparedData& prepared
) {
    auto scene = std::unique_ptr<VolumeScene>(new VolumeScene(device, cudaResources, prepared.volumeData));
    scene->histogram = prepared.histogram;
    return scene;
}
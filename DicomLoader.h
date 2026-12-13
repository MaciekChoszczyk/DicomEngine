#pragma once 
#include "VulkanTypes.h"

#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>


class DicomLoader {
public:

	struct VolumeData {
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t depth = 1;

		std::vector<uint8_t> pixelData;

		// do Housfielda
		double rescaleSlope = 1.0;
		double rescaleIntercept = 0.0;

		double spacingX = 1.0;
		double spacingY = 1.0;
		double spacingZ = 1.0;

		std::vector<float> computeHistogram(int numBins = 1024) const;
	};

	static bool LoadFile(const std::string& filePath, VolumeData& outVolume);
	
	static bool LoadDirectory(const std::string& directoryPath, VolumeData& outVolume);
	static bool LoadJp2Directory(const std::string& directoryPath, VolumeData& outVolume, double voxelSpacingMm = 0.016936);
	static bool LoadNiftiFile(const std::string& filePath, VolumeData& outVolume);
	static bool LoadAuto(const std::filesystem::path& path, VolumeData& outVolume, double defaultJp2Spacing = 0.016936);
};
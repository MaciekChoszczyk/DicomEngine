#include "DicomLoader.h"
#include <gdcmImageReader.h>
#include <gdcmAttribute.h>
#include <gdcmIPPSorter.h>
#include <iostream>
#include <filesystem>


bool DicomLoader::LoadFile(const std::string& filePath, VolumeData& outVolume) {
	gdcm::ImageReader reader;
	reader.SetFileName(filePath.c_str());

	if (!reader.Read()) {
		std::cerr << "DicomLoader Failed to read Dicom file: " << filePath << '\n';
		return false;
	}

	const gdcm::Image& image = reader.GetImage();

	const unsigned int* dims = image.GetDimensions();
	outVolume.width = dims[0];
	outVolume.height = dims[1];
	if (image.GetNumberOfDimensions() > 2) {
		outVolume.depth = dims[2];
	}

	unsigned long bufferLength = image.GetBufferLength();
	outVolume.pixelData.resize(bufferLength);
	image.GetBuffer(reinterpret_cast<char*>(outVolume.pixelData.data()));

	std::cout << "DicomLoader Loaded Dicom file: " << filePath << " Width " << outVolume.width << " Height "
		<< outVolume.height << " Depth " << outVolume.depth << " BufferLength " << bufferLength << '\n';

	return true;
}

bool DicomLoader::LoadDirectory(const std::string& directoryPath, VolumeData& outVolume) {
    std::vector<std::string> dicomPaths;

    if (!std::filesystem::exists(directoryPath) || !std::filesystem::is_directory(directoryPath)) {
        std::cerr << "DicomLoader: Directory does not exist: " << directoryPath << '\n';
        return false;
    }

    for (const auto& entry : std::filesystem::directory_iterator(directoryPath)) {
        if (entry.is_regular_file()) {
            auto path = entry.path();
            if (path.extension() == ".dcm") {
                dicomPaths.push_back(std::filesystem::absolute(path).string());
            }
        }
    }

    if (dicomPaths.empty()) {
        std::cerr << "DicomLoader: No DICOM files found in directory\n";
        return false;
    }

    gdcm::IPPSorter sorter;
    sorter.SetComputeZSpacing(true);

    if (!sorter.Sort(dicomPaths)) {
        std::cerr << "DicomLoader: Failed to sort DICOM files\n";
        return false;
    }

    std::vector<std::string> sortedPaths = sorter.GetFilenames();
    if (sortedPaths.empty()) {
        std::cerr << "DicomLoader: Sorted paths list is empty!\n";
        return false;
    }

    {
        gdcm::ImageReader metaReader;
        metaReader.SetFileName(sortedPaths[0].c_str());
        if (!metaReader.Read()) {
            std::cerr << "DicomLoader: Failed to read metadata from slice 0: " << sortedPaths[0] << '\n';
            return false;
        }

        const gdcm::Image& image = metaReader.GetImage();
        outVolume.rescaleSlope = image.GetSlope();
        outVolume.rescaleIntercept = image.GetIntercept();

        const unsigned int* dims = image.GetDimensions();
        outVolume.width = dims[0];
        outVolume.height = dims[1];
        outVolume.depth = static_cast<uint32_t>(sortedPaths.size());

        const double* spacing = image.GetSpacing();
        outVolume.spacingX = spacing[0];
        outVolume.spacingY = spacing[1];

        double zSpacing = sorter.GetZSpacing();
        if (zSpacing <= 0.0001 && image.GetNumberOfDimensions() > 2) {
            zSpacing = spacing[2];
        }
        if (zSpacing <= 0.0001) {
            const gdcm::DataSet& ds = metaReader.GetFile().GetDataSet();
            gdcm::Tag tagSliceThickness(0x0018, 0x0050);
            if (ds.FindDataElement(tagSliceThickness)) {
                gdcm::Attribute<0x0018, 0x0050> at;
                at.SetFromDataElement(ds.GetDataElement(tagSliceThickness));
                zSpacing = at.GetValue();
            }
        }
        if (zSpacing <= 0.0001) {
            std::cerr << "DicomLoader WARNING: Z Spacing wynosi 0! Ustawiam domyslnie 1.0mm\n";
            zSpacing = 1.0;
        }
        outVolume.spacingZ = zSpacing;

        std::cout << "DICOM Spacing -> X: " << outVolume.spacingX
            << " mm, Y: " << outVolume.spacingY
            << " mm, Z: " << outVolume.spacingZ << " mm\n";

    } 

    
    size_t bytesPerPixel = 2; // R16
    size_t sliceSizeBytes = static_cast<size_t>(outVolume.width) * outVolume.height * bytesPerPixel;
    outVolume.pixelData.resize(sliceSizeBytes * outVolume.depth);

    
    for (size_t i = 0; i < sortedPaths.size(); ++i) {
        gdcm::ImageReader sliceReader;
        sliceReader.SetFileName(sortedPaths[i].c_str());

        if (!sliceReader.Read()) {
            std::cerr << "DicomLoader: Failed to read slice " << i << ": " << sortedPaths[i] << '\n';
            return false;
        }

        uint8_t* destPtr = outVolume.pixelData.data() + (i * sliceSizeBytes);
        sliceReader.GetImage().GetBuffer(reinterpret_cast<char*>(destPtr));
    }

    std::cout << "Successfully loaded volume: "
        << outVolume.width << "x" << outVolume.height << "x" << outVolume.depth
        << " (" << sortedPaths.size() << " slices)\n";

    return true;
}
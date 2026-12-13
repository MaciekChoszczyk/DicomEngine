#include "DicomLoader.h"

#include <gdcmImageReader.h>
#include <gdcmAttribute.h>
#include <gdcmIPPSorter.h>

#include <iostream>
#include <filesystem>
#include <algorithm>
#include <execution>
#include <fstream>

#if __has_include(<openjpeg-2.5/openjpeg.h>)
#include <openjpeg-2.5/openjpeg.h>
#else
#include <openjpeg.h>
#endif
#pragma comment(lib, "openjp2.lib")

namespace {
#pragma pack(push, 1)
    struct Nifti1Header {
        int32_t sizeof_hdr;
        char    data_type[10];
        char    db_name[18];
        int32_t extents;
        int16_t session_error;
        char    regular;
        char    dim_info;
        int16_t dim[8];
        float   intent_p1, intent_p2, intent_p3;
        int16_t intent_code;
        int16_t datatype;
        int16_t bitpix;
        int16_t slice_start;
        float   pixdim[8];
        float   vox_offset;
        float   scl_slope;
        float   scl_inter;
        int16_t slice_end;
        char    slice_code;
        char    xyzt_units;
        float   cal_max, cal_min;
        float   slice_duration;
        float   toffset;
        int32_t glmax, glmin;
        char    descrip[80];
        char    aux_file[24];
        int16_t qform_code, sform_code;
        float   quatern_b, quatern_c, quatern_d;
        float   qoffset_x, qoffset_y, qoffset_z;
        float   srow_x[4], srow_y[4], srow_z[4];
        char    intent_name[16];
        char    magic[4];
    };
#pragma pack(pop)
} // namespace

std::vector<float> DicomLoader::VolumeData::computeHistogram(int numBins) const {
    std::vector<float> outHistogram;
    if (pixelData.size() < 2) return outHistogram;

    const size_t voxelCount = pixelData.size() / sizeof(uint16_t);
    const uint16_t* rawPixels = reinterpret_cast<const uint16_t*>(pixelData.data());

    const float minHU = -1024.0f;
    const float maxHU = 3072.0f;
    const float range = maxHU - minHU;

    std::vector<uint32_t> counts(numBins, 0);
    const float slope = static_cast<float>(rescaleSlope);
    const float intercept = static_cast<float>(rescaleIntercept);
    const bool isSigned = (intercept >= -100.0f);

    for (size_t i = 0; i < voxelCount; ++i) {
        float raw = static_cast<float>(rawPixels[i]);
        if (isSigned && raw > 32767.0f) {
            raw -= 65536.0f;
        }

        float hu = raw * slope + intercept;
        if (hu < minHU || hu > maxHU) continue;

        float t = (hu - minHU) / range;
        int bin = std::clamp(static_cast<int>(t * (numBins - 1)), 0, numBins - 1);
        counts[bin]++;
    }

    int startBin = static_cast<int>(((-950.0f - minHU) / range) * numBins);
    uint32_t maxCount = 1;
    for (int i = std::max(0, startBin); i < numBins; ++i) {
        maxCount = std::max(maxCount, counts[i]);
    }

    outHistogram.resize(numBins);
    const float logMax = std::log1p(static_cast<float>(maxCount));
    for (int i = 0; i < numBins; ++i) {
        outHistogram[i] = std::clamp(std::log1p(static_cast<float>(counts[i])) / logMax, 0.0f, 1.0f);
    }

    return outHistogram;
}

bool DicomLoader::LoadFile(const std::string& filePath, VolumeData& outVolume) {
    gdcm::ImageReader reader;
    reader.SetFileName(filePath.c_str());

    if (!reader.Read()) {
        std::cerr << "DicomLoader Failed to read Dicom file: " << filePath << '\n';
        return false;
    }

    const gdcm::Image& image = reader.GetImage();

    outVolume.rescaleSlope = image.GetSlope();
    outVolume.rescaleIntercept = image.GetIntercept();

    const unsigned int* dims = image.GetDimensions();
    outVolume.width = dims[0];
    outVolume.height = dims[1];
    outVolume.depth = (image.GetNumberOfDimensions() > 2) ? dims[2] : 1;

    const double* spacing = image.GetSpacing();
    outVolume.spacingX = (spacing[0] > 0.0001) ? spacing[0] : 1.0;
    outVolume.spacingY = (spacing[1] > 0.0001) ? spacing[1] : 1.0;
    outVolume.spacingZ = (image.GetNumberOfDimensions() > 2 && spacing[2] > 0.0001) ? spacing[2] : outVolume.spacingX;

    unsigned long bufferLength = image.GetBufferLength();
    outVolume.pixelData.resize(bufferLength);
    image.GetBuffer(reinterpret_cast<char*>(outVolume.pixelData.data()));

    std::cout << "DicomLoader Loaded Multi-frame DICOM: " << filePath
        << " (" << outVolume.width << "x" << outVolume.height << "x" << outVolume.depth << ")"
        << " Slope: " << outVolume.rescaleSlope
        << " Intercept: " << outVolume.rescaleIntercept
        << " Spacing: " << outVolume.spacingX << "x" << outVolume.spacingY << "x" << outVolume.spacingZ << '\n';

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

namespace {
    bool decodeJp2Slice(const std::string& filePath, std::vector<int32_t>& outPixels, uint32_t& outW, uint32_t& outH, uint32_t& outPrec) {
        opj_stream_t* stream = opj_stream_create_default_file_stream(filePath.c_str(), OPJ_TRUE);
        if (!stream) return false;

        opj_codec_t* codec = opj_create_decompress(OPJ_CODEC_JP2);
        if (!codec) {
            opj_stream_destroy(stream);
            return false;
        }

        opj_dparameters_t params{};
        opj_set_default_decoder_parameters(&params);

        if (!opj_setup_decoder(codec, &params)) {
            opj_destroy_codec(codec);
            opj_stream_destroy(stream);
            return false;
        }

        opj_image_t* image = nullptr;
        if (!opj_read_header(stream, codec, &image) || !opj_decode(codec, stream, image)) {
            if (image) opj_image_destroy(image);
            opj_destroy_codec(codec);
            opj_stream_destroy(stream);
            return false;
        }

        opj_end_decompress(codec, stream);

        outW = image->comps[0].w;
        outH = image->comps[0].h;
        outPrec = image->comps[0].prec;

        size_t count = static_cast<size_t>(outW) * outH;
        outPixels.assign(image->comps[0].data, image->comps[0].data + count);

        opj_image_destroy(image);
        opj_destroy_codec(codec);
        opj_stream_destroy(stream);
        return true;
    }
} // namespace

bool DicomLoader::LoadJp2Directory(const std::string& directoryPath, VolumeData& outVolume, double voxelSpacingMm) {
    namespace fs = std::filesystem;
    if (!fs::exists(directoryPath) || !fs::is_directory(directoryPath)) {
        std::cerr << "DicomLoader: Directory does not exist: " << directoryPath << '\n';
        return false;
    }

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(directoryPath)) {
        if (entry.is_regular_file() && entry.path().extension() == ".jp2") {
            files.push_back(entry.path());
        }
    }

    if (files.empty()) {
        std::cerr << "DicomLoader: No JP2 files found in directory\n";
        return false;
    }

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
        });

    std::vector<int32_t> firstSlice;
    uint32_t w = 0, h = 0, prec = 16;
    if (!decodeJp2Slice(files[0].string(), firstSlice, w, h, prec)) {
        std::cerr << "DicomLoader: Failed to decode first JP2 slice: " << files[0] << '\n';
        return false;
    }

    outVolume.width = w;
    outVolume.height = h;
    outVolume.depth = static_cast<uint32_t>(files.size());
    outVolume.spacingX = voxelSpacingMm;
    outVolume.spacingY = voxelSpacingMm;
    outVolume.spacingZ = voxelSpacingMm;
    outVolume.rescaleSlope = 1.0;
    outVolume.rescaleIntercept = 0.0;

    size_t slicePixels = static_cast<size_t>(w) * h;
    outVolume.pixelData.resize(slicePixels * outVolume.depth * sizeof(uint16_t));
    uint16_t* dstAll = reinterpret_cast<uint16_t*>(outVolume.pixelData.data());

    float maxPossible = static_cast<float>((1u << prec) - 1u);

    std::vector<size_t> indices(files.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = i;

    std::for_each(std::execution::par, indices.begin(), indices.end(), [&](size_t z) {
        std::vector<int32_t> sliceData;
        uint32_t sw = 0, sh = 0, sprec = 0;

        if (z == 0) {
            sliceData = std::move(firstSlice);
        } else if (!decodeJp2Slice(files[z].string(), sliceData, sw, sh, sprec)) {
            return;
        }

        uint16_t* dstSlice = dstAll + z * slicePixels;
        for (size_t i = 0; i < slicePixels; ++i) {
            float norm = static_cast<float>(sliceData[i]) / maxPossible;
            int16_t mapped = static_cast<int16_t>(norm * 4000.0f - 1000.0f);
            dstSlice[i] = static_cast<uint16_t>(mapped);
        }
        });

    std::cout << "Successfully loaded JP2 volume: "
        << outVolume.width << "x" << outVolume.height << "x" << outVolume.depth
        << " (" << prec << "-bit)\n";
    return true;
}

bool DicomLoader::LoadNiftiFile(const std::string& filePath, VolumeData& outVolume) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        std::cerr << "DicomLoader: Failed to open NIfTI file: " << filePath << '\n';
        return false;
    }

    Nifti1Header hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(Nifti1Header));
    if (!file || hdr.sizeof_hdr != 348) {
        std::cerr << "DicomLoader: Invalid NIfTI-1 header (sizeof_hdr=" << hdr.sizeof_hdr
            << ") in file: " << filePath << '\n';
        return false;
    }

    outVolume.width = static_cast<uint32_t>(std::max<int16_t>(hdr.dim[1], 1));
    outVolume.height = static_cast<uint32_t>(std::max<int16_t>(hdr.dim[2], 1));
    outVolume.depth = static_cast<uint32_t>(std::max<int16_t>(hdr.dim[3], 1));

    outVolume.spacingX = (hdr.pixdim[1] > 0.0001f) ? static_cast<double>(hdr.pixdim[1]) : 1.0;
    outVolume.spacingY = (hdr.pixdim[2] > 0.0001f) ? static_cast<double>(hdr.pixdim[2]) : 1.0;
    outVolume.spacingZ = (hdr.pixdim[3] > 0.0001f) ? static_cast<double>(hdr.pixdim[3]) : 1.0;

    bool validSlope = !std::isnan(hdr.scl_slope) && hdr.scl_slope != 0.0f;
    bool validInter = !std::isnan(hdr.scl_inter);
    outVolume.rescaleSlope = validSlope ? static_cast<double>(hdr.scl_slope) : 1.0;
    outVolume.rescaleIntercept = validInter ? static_cast<double>(hdr.scl_inter) : 0.0;

    size_t voxelCount = static_cast<size_t>(outVolume.width) * outVolume.height * outVolume.depth;
    outVolume.pixelData.resize(voxelCount * sizeof(uint16_t));

    size_t offset = (!std::isnan(hdr.vox_offset) && hdr.vox_offset >= 352.0f)
        ? static_cast<size_t>(hdr.vox_offset)
        : 352;
    file.seekg(offset, std::ios::beg);

    uint16_t* dst = reinterpret_cast<uint16_t*>(outVolume.pixelData.data());

    if (hdr.datatype == 4 || hdr.datatype == 512) {
        // int16 (4) lub uint16 (512) — pasuje 1:1 do sampleRawHU w CUDA
        file.read(reinterpret_cast<char*>(dst), voxelCount * sizeof(uint16_t));
    } else if (hdr.datatype == 16) {
        // float32
        std::vector<float> fbuf(voxelCount);
        file.read(reinterpret_cast<char*>(fbuf.data()), voxelCount * sizeof(float));

        auto [minIt, maxIt] = std::minmax_element(fbuf.begin(), fbuf.end());
        float minVal = *minIt;
        float maxVal = *maxIt;
        float range = std::max(maxVal - minVal, 1e-5f);

        float maxTarget = (minVal < -100.0f) ? 65535.0f : 32767.0f;
        outVolume.rescaleSlope = static_cast<double>(range / maxTarget);
        outVolume.rescaleIntercept = static_cast<double>(minVal);

        for (size_t i = 0; i < voxelCount; ++i) {
            float norm = std::clamp((fbuf[i] - minVal) / range, 0.0f, 1.0f);
            dst[i] = static_cast<uint16_t>(norm * maxTarget);
        }
    } else if (hdr.datatype == 64) {
        // float64 (double — domyślny format zapisu z Pythona / nibabel)
        std::vector<double> dbuf(voxelCount);
        file.read(reinterpret_cast<char*>(dbuf.data()), voxelCount * sizeof(double));

        auto [minIt, maxIt] = std::minmax_element(dbuf.begin(), dbuf.end());
        double minVal = *minIt;
        double maxVal = *maxIt;
        double range = std::max(maxVal - minVal, 1e-5);

        double maxTarget = (minVal < -100.0) ? 65535.0 : 32767.0;
        outVolume.rescaleSlope = range / maxTarget;
        outVolume.rescaleIntercept = minVal;

        for (size_t i = 0; i < voxelCount; ++i) {
            double norm = std::clamp((dbuf[i] - minVal) / range, 0.0, 1.0);
            dst[i] = static_cast<uint16_t>(norm * maxTarget);
        }
    } else if (hdr.datatype == 8 || hdr.datatype == 768) {
        // int32 (8) lub uint32 (768)
        std::vector<int32_t> ibuf(voxelCount);
        file.read(reinterpret_cast<char*>(ibuf.data()), voxelCount * sizeof(int32_t));
        for (size_t i = 0; i < voxelCount; ++i) {
            dst[i] = static_cast<uint16_t>(static_cast<int16_t>(std::clamp(ibuf[i], -32768, 32767)));
        }
    } else if (hdr.datatype == 2 || hdr.datatype == 256) {
        // uint8 (2) lub int8 (256) — np. maski segmentacji 0/1
        std::vector<uint8_t> bbuf(voxelCount);
        file.read(reinterpret_cast<char*>(bbuf.data()), voxelCount);
        outVolume.rescaleSlope = 1.0;
        outVolume.rescaleIntercept = 0.0;
        for (size_t i = 0; i < voxelCount; ++i) {
            dst[i] = static_cast<uint16_t>(bbuf[i]) * 500;
        }
    } else {
        std::cerr << "DicomLoader: Unsupported NIfTI datatype: " << hdr.datatype << " in " << filePath << '\n';
        return false;
    }

    if (!file) {
        std::cerr << "DicomLoader: Unexpected EOF while reading voxel data from: " << filePath << '\n';
        return false;
    }

    std::cout << "Successfully loaded NIfTI volume: "
        << outVolume.width << "x" << outVolume.height << "x" << outVolume.depth
        << " | spacing: " << outVolume.spacingX << "x" << outVolume.spacingY << "x" << outVolume.spacingZ
        << " | datatype=" << hdr.datatype << '\n';
    return true;
}

bool DicomLoader::LoadAuto(const std::filesystem::path& path, VolumeData& outVolume, double defaultJp2Spacing) {
    namespace fs = std::filesystem;

    std::error_code ec;
    if (!fs::exists(path, ec)) {
        std::cerr << "DicomLoader: Path does not exist: " << path << '\n';
        return false;
    }

    outVolume = VolumeData{};
    const std::string pathStr = path.string();

    auto toLower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
        };

    if (fs::is_directory(path, ec)) {
        bool hasJp2 = false;
        bool hasDcm = false;

        for (const auto& entry : fs::directory_iterator(path, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = toLower(entry.path().extension().string());
            if (ext == ".jp2") {
                hasJp2 = true;
                break;
            }
            if (ext == ".dcm") {
                hasDcm = true;
            }
        }

        if (hasJp2) {
            return LoadJp2Directory(pathStr, outVolume, defaultJp2Spacing);
        }
        if (hasDcm) {
            return LoadDirectory(pathStr, outVolume);
        }

        std::cerr << "DicomLoader: No supported (.dcm / .jp2) files found in directory: " << path << '\n';
        return false;
    }

    if (fs::is_regular_file(path, ec)) {
        const std::string ext = toLower(path.extension().string());
        if (ext == ".nii") {
            return LoadNiftiFile(pathStr, outVolume);
        }
        if (ext == ".gz" && toLower(path.stem().extension().string()) == ".nii") {
            std::cerr << "DicomLoader: Compressed .nii.gz is not supported yet, unpack to .nii first: " << path << '\n';
            return false;
        }
        return LoadFile(pathStr, outVolume);
    }

    std::cerr << "DicomLoader: Unsupported path type: " << path << '\n';
    return false;
}
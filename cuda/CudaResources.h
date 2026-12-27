#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cuda_runtime.h>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <array>

class CudaResources {
public:
	CudaResources();
	~CudaResources() noexcept;

	CudaResources(const CudaResources&) = delete;
	CudaResources& operator=(const CudaResources&) = delete;

	void bindOutputImage(uint32_t index, HANDLE win32Handle, VkDeviceSize allocationSize, uint32_t width, uint32_t height);
	void releaseOutputImage(uint32_t index) noexcept;
	void releaseAllOutputImages() noexcept;

	void uploadVolume3D(const void* data, uint32_t width, uint32_t height, uint32_t depth);
	void releaseVolume3D() noexcept;

	void uploadTransferFunction1D(const float4* rgbaData, uint32_t width);
	void releaseTransferFunction1D() noexcept;

	cudaTextureObject_t getTransferFunctionTexture() const { return tfTex1d; }

	cudaStream_t getStream() const { return stream; }
	cudaSurfaceObject_t getOutputSurface(uint32_t index) const { return outputSurface[index]; }
	cudaTextureObject_t getVolumeTexture() const { return volumeTex3D; }
private:
	cudaStream_t stream = nullptr; // vkqueue

	std::array<cudaExternalMemory_t, 2> extMemOutput{ nullptr, nullptr }; //vkdevicememory
	std::array<cudaMipmappedArray_t, 2> outputMipArray{ nullptr, nullptr }; // vkimage
	std::array<cudaArray_t, 2> outputLevel0Array{ nullptr, nullptr }; // vkimagesubresource
	std::array<cudaSurfaceObject_t, 2> outputSurface{ 0, 0 }; // vkimageview

	cudaArray_t volumeArray = nullptr;
	cudaTextureObject_t volumeTex3D = 0;

	cudaArray_t tfArray = nullptr;
	cudaTextureObject_t tfTex1d = 0;
};
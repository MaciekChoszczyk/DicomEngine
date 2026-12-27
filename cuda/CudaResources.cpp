#include <cuda/CudaResources.h>
#include <stdexcept>
#include <string>

namespace {
	void checkCuda(cudaError_t err, const char* msg) {
		if (err != cudaSuccess) {
			throw std::runtime_error(std::string(msg) + ": " + cudaGetErrorString(err));
		}
	}
}

CudaResources::CudaResources() {
	checkCuda(cudaStreamCreate(&stream), "Failed to create CUDA stream");
}

CudaResources::~CudaResources() noexcept {
	releaseAllOutputImages();
	releaseVolume3D();
	releaseTransferFunction1D();

	if (stream != nullptr) {
		cudaStreamDestroy(stream);
		stream = nullptr;
	}
}

void CudaResources::bindOutputImage(uint32_t index, HANDLE win32Handle, VkDeviceSize allocationSize, uint32_t width, uint32_t height) {
	if (index >= extMemOutput.size()) {
		throw std::out_of_range("CudaResources::bindOutputImage index out of range");
	}
	releaseOutputImage(index);

	cudaExternalMemoryHandleDesc memHandleDesc{};
	memHandleDesc.type = cudaExternalMemoryHandleTypeOpaqueWin32;
	memHandleDesc.handle.win32.handle = win32Handle;
	memHandleDesc.size = allocationSize;

	checkCuda(cudaImportExternalMemory(&extMemOutput[index], &memHandleDesc), "Failed to import Vulkan memory");

	cudaExternalMemoryMipmappedArrayDesc mipDesc{};
	mipDesc.offset = 0;
	mipDesc.formatDesc = cudaCreateChannelDesc(32, 32, 32, 32, cudaChannelFormatKindFloat);
	mipDesc.extent = make_cudaExtent(width, height, 0);
	mipDesc.flags = cudaArraySurfaceLoadStore;
	mipDesc.numLevels = 1;

	checkCuda(cudaExternalMemoryGetMappedMipmappedArray(&outputMipArray[index], extMemOutput[index], &mipDesc), "Failed to map mipmapped array");
	checkCuda(cudaGetMipmappedArrayLevel(&outputLevel0Array[index], outputMipArray[index], 0), "Failed to get mip level 0");

	cudaResourceDesc resDesc{};
	resDesc.resType = cudaResourceTypeArray;
	resDesc.res.array.array = outputLevel0Array[index];

	checkCuda(cudaCreateSurfaceObject(&outputSurface[index], &resDesc), "Failed to create CUDA surface object");
}



void CudaResources::releaseOutputImage(uint32_t index) noexcept {
	if (index >= extMemOutput.size()) {
		return;
	}
	if (outputSurface[index] != 0) {
		cudaDestroySurfaceObject(outputSurface[index]);
		outputSurface[index] = 0;
	}
	outputLevel0Array[index] = nullptr;

	if (outputMipArray[index] != nullptr) {
		cudaFreeMipmappedArray(outputMipArray[index]);
		outputMipArray[index] = nullptr;
	}
	if (extMemOutput[index] != nullptr) {
		cudaDestroyExternalMemory(extMemOutput[index]);
		extMemOutput[index] = nullptr;
	}
}

void CudaResources::releaseAllOutputImages() noexcept {
	for (uint32_t i = 0; i < static_cast<uint32_t>(extMemOutput.size()); ++i) {
		releaseOutputImage(i);
	}
}

void CudaResources::releaseVolume3D() noexcept {
	if (volumeTex3D != 0) {
		cudaDestroyTextureObject(volumeTex3D);
		volumeTex3D = 0;
	}
	if (volumeArray != nullptr) {
		cudaFreeArray(volumeArray);
		volumeArray = nullptr;
	}
}

void CudaResources::uploadVolume3D(const void* data, uint32_t width, uint32_t height, uint32_t depth) {
	releaseVolume3D();

	cudaChannelFormatDesc channelDesc = cudaCreateChannelDesc(16, 0, 0, 0, cudaChannelFormatKindUnsigned);
	cudaExtent extent = make_cudaExtent(width, height, depth);

	checkCuda(cudaMalloc3DArray(&volumeArray, &channelDesc, extent), "Failed to allocate 3D volume array");

	cudaMemcpy3DParms copyParams{};
	copyParams.srcPtr = make_cudaPitchedPtr(const_cast<void*>(data), width * sizeof(uint16_t), width, height);
	copyParams.dstArray = volumeArray;
	copyParams.extent = extent;
	copyParams.kind = cudaMemcpyHostToDevice;

	checkCuda(cudaMemcpy3D(&copyParams), "Failed to copy 3D volume to device");

	cudaResourceDesc resDesc{};
	resDesc.resType = cudaResourceTypeArray;
	resDesc.res.array.array = volumeArray;

	cudaTextureDesc texDesc{};
	texDesc.addressMode[0] = cudaAddressModeClamp;
	texDesc.addressMode[1] = cudaAddressModeClamp;
	texDesc.addressMode[2] = cudaAddressModeClamp;
	texDesc.filterMode = cudaFilterModeLinear;
	texDesc.readMode = cudaReadModeNormalizedFloat;
	texDesc.normalizedCoords = 1;

	checkCuda(cudaCreateTextureObject(&volumeTex3D, &resDesc, &texDesc, nullptr), "Failed to create 3D volume texture");
}

void CudaResources::releaseTransferFunction1D() noexcept {
	if (tfTex1d != 0) {
		cudaDestroyTextureObject(tfTex1d);
		tfTex1d = 0;
	}
	if (tfArray != nullptr) {
		cudaFreeArray(tfArray);
		tfArray = nullptr;
	}
}

void CudaResources::uploadTransferFunction1D(const float4* rgbaData, uint32_t width) {
	releaseTransferFunction1D();

	
	cudaChannelFormatDesc channelDesc = cudaCreateChannelDesc(32, 32, 32, 32, cudaChannelFormatKindFloat);
	cudaExtent extent = make_cudaExtent(width, 0, 0);

	checkCuda(cudaMalloc3DArray(&tfArray, &channelDesc, extent), "Failed to allocate 1D TF array");

	cudaMemcpy3DParms copyParams{};
	copyParams.srcPtr = make_cudaPitchedPtr(const_cast<float4*>(rgbaData), width * sizeof(float4), width, 1);
	copyParams.dstArray = tfArray;
	copyParams.extent = make_cudaExtent(width, 1, 1);
	copyParams.kind = cudaMemcpyHostToDevice;

	checkCuda(cudaMemcpy3D(&copyParams), "Failed to copy 1D TF to device");

	cudaResourceDesc resDesc{};
	resDesc.resType = cudaResourceTypeArray;
	resDesc.res.array.array = tfArray;

	cudaTextureDesc texDesc{};
	texDesc.addressMode[0] = cudaAddressModeClamp;
	texDesc.filterMode = cudaFilterModeLinear;     
	texDesc.readMode = cudaReadModeElementType;    
	texDesc.normalizedCoords = 1;                  

	checkCuda(cudaCreateTextureObject(&tfTex1d, &resDesc, &texDesc, nullptr), "Failed to create 1D TF texture");
}
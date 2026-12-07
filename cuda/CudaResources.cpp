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
	releaseOutputImage();
	releaseTransferFunction1D();

	if (stream != nullptr) {
		cudaStreamDestroy(stream);
		stream = nullptr;
	}
}

void CudaResources::bindOutputImage(HANDLE win32Handle, VkDeviceSize allocationSize, uint32_t width, uint32_t height) {
	releaseOutputImage();

	cudaExternalMemoryHandleDesc memHandleDesc{};
	memHandleDesc.type = cudaExternalMemoryHandleTypeOpaqueWin32;
	memHandleDesc.handle.win32.handle = win32Handle;
	memHandleDesc.size = allocationSize;

	checkCuda(cudaImportExternalMemory(&extMemOutput, &memHandleDesc), "Failed to import Vulkan memory");

	cudaExternalMemoryMipmappedArrayDesc mipDesc{};
	mipDesc.offset = 0;
	mipDesc.formatDesc = cudaCreateChannelDesc(32, 32, 32, 32, cudaChannelFormatKindFloat);
	mipDesc.extent = make_cudaExtent(width, height, 0);
	mipDesc.flags = cudaArraySurfaceLoadStore;
	mipDesc.numLevels = 1;

	checkCuda(cudaExternalMemoryGetMappedMipmappedArray(&outputMipArray, extMemOutput, &mipDesc), "Failed to map mipmapped array");
	checkCuda(cudaGetMipmappedArrayLevel(&outputLevel0Array, outputMipArray, 0), "Failed to get mip level 0");

	cudaResourceDesc resDesc{};
	resDesc.resType = cudaResourceTypeArray;
	resDesc.res.array.array = outputLevel0Array;

	checkCuda(cudaCreateSurfaceObject(&outputSurface, &resDesc), "Failed to create CUDA surface object");
}

void CudaResources::releaseOutputImage() noexcept {
	if (outputSurface != 0) {
		cudaDestroySurfaceObject(outputSurface);
		outputSurface = 0;
	}
	outputLevel0Array = nullptr;

	if (outputMipArray != nullptr) {
		cudaFreeMipmappedArray(outputMipArray);
		outputMipArray = nullptr;
	}
	if (extMemOutput != nullptr) {
		cudaDestroyExternalMemory(extMemOutput);
		extMemOutput = nullptr;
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

	// 4 kanały po 32-bit float (R, G, B, Alpha)
	cudaChannelFormatDesc channelDesc = cudaCreateChannelDesc(32, 32, 32, 32, cudaChannelFormatKindFloat);
	cudaExtent extent = make_cudaExtent(width, 0, 0); // height = 0 i depth = 0 oznacza teksturę 1D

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
	texDesc.addressMode[0] = cudaAddressModeClamp; // wartość spoza [0, 1] przykleja się do krawędzi
	texDesc.filterMode = cudaFilterModeLinear;     // sprzętowa interpolacja liniowa między punktami LUT
	texDesc.readMode = cudaReadModeElementType;    // odczytujemy bezpośrednio float4 (bez normalizacji)
	texDesc.normalizedCoords = 1;                  // próbkujemy współrzędną u w [0.0, 1.0]

	checkCuda(cudaCreateTextureObject(&tfTex1d, &resDesc, &texDesc, nullptr), "Failed to create 1D TF texture");
}
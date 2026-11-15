#pragma once
#include <cuda_runtime.h>
#include <cstdint>
#include <VulkanTypes.h>

struct CudaFrameContext {
	cudaStream_t stream = nullptr;
	cudaTextureObject_t volumeTex3D = 0;
	cudaTextureObject_t tfTex1d = 0;

	float4* d_outputRGBA = nullptr;
	uint32_t width = 0;
	uint32_t height = 0;

	WindowingPushConstant pc{};
};
#pragma once
#include <cuda_runtime.h>
#include <cstdint>
#include <VulkanTypes.h>

struct CudaFrameContext {
	cudaStream_t stream = nullptr;
	cudaTextureObject_t volumeTex3D = 0;
	cudaTextureObject_t tfTex1d = 0;

	cudaSurfaceObject_t outputSurface = 0;
	uint32_t width = 0;
	uint32_t height = 0;
	float time = 0.0f;

	WindowingPushConstant pc{};
};
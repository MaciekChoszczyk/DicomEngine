#pragma once
#include <cuda_runtime.h>
#include <cstdint>
#include <VulkanTypes.h>
#include <cuda/CudaTypes.h>


class ICudaVolumePipeline {
public:
	virtual ~ICudaVolumePipeline() = default;

	virtual void render(const CudaFrameContext& ctx) = 0;
	virtual void onResize(uint32_t width, uint32_t height) = 0;
};
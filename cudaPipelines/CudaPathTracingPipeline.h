#pragma once

#include <cudaPipelines/ICudaVolumePipeline.h>
#include <denoiser/OptixDenoiserWrapper.h>
#include <cuda_runtime.h>
#include <cstdint>

class CudaPathTracingPipeline : public ICudaVolumePipeline {
public:
	CudaPathTracingPipeline() = default;
	~CudaPathTracingPipeline() noexcept override;

	CudaPathTracingPipeline(const CudaPathTracingPipeline&) = delete;
	CudaPathTracingPipeline& operator=(const CudaPathTracingPipeline&) = delete;

	void render(const CudaFrameContext& ctx) override;
	void onResize(uint32_t width, uint32_t height) override;

private:
	void allocateBuffers(uint32_t width, uint32_t height);
	void releaseBuffers() noexcept;

	float4* d_accumBuffer = nullptr;
	float4* d_denoisedBuffer = nullptr;
	OptixDenoiserWrapper m_denoiser;

	float4* d_albedoBuffer = nullptr;
	float4* d_normalBuffer = nullptr;

	uint32_t m_width = 0;
	uint32_t m_height = 0;
	bool m_useDenoiser = true;
};
#pragma once

#include <cstdint>
#include <cuda.h>
#include <cuda_runtime.h>
#include <optix.h>

class OptixDenoiserWrapper {
public:
	OptixDenoiserWrapper() = default;
	~OptixDenoiserWrapper();

	// Inicjalizuje denoiser dla zadanej rozdzielczości na AKTUALNYM kontekście CUDA
	bool init(uint32_t width, uint32_t height);

	// Odszumia liniowy bufor HDR (input -> output) na tym samym strumieniu co Path Tracer
	bool denoise(const float4* d_inputHDR, const float4* d_albedoHDR, const float4* d_normalHDR, float4* d_outputHDR, cudaStream_t stream);

	void destroy();

	bool isInitialized() const { return m_denoiser != nullptr; }
	uint32_t getWidth() const { return m_width; }
	uint32_t getHeight() const { return m_height; }

private:
	uint32_t m_width = 0;
	uint32_t m_height = 0;

	CUcontext m_cudaContext = nullptr;
	OptixDeviceContext m_optixContext = nullptr;
	OptixDenoiser m_denoiser = nullptr;

	CUdeviceptr m_d_state = 0;
	CUdeviceptr m_d_scratch = 0;
	size_t m_stateSize = 0;
	size_t m_scratchSize = 0;
};
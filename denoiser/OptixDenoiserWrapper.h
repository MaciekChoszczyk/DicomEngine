#pragma once

#include <cstdint>
#include <vector>
#include <string>

#include <cuda.h>
#include <cuda_runtime.h>

#include <optix.h>

class OptixDenoiserWrapper {
public:
	OptixDenoiserWrapper() = default;
	~OptixDenoiserWrapper();

	bool init(uint32_t width, uint32_t height);

	bool denoise(CUdeviceptr inputBuffer, CUdeviceptr outputBuffer, CUdeviceptr normalOutput,
		CUdeviceptr outputFlow, CUdeviceptr d_prevOutput, bool resetHistory = false);

	void destroy();

private:
	uint32_t m_width = 0;
	uint32_t m_height = 0;

	CUcontext m_cudaContext = nullptr; // cuda for vkdevice 
	OptixDeviceContext m_optixContext = nullptr; // layer on top of cudacontext
	OptixDenoiser m_denoiser = nullptr;
	cudaStream_t m_cudaStream = nullptr; // cuda for vkqueue

	CUdeviceptr m_d_state = 0;
	CUdeviceptr m_d_scratch = 0;
	size_t m_stateSize = 0;
	size_t m_scratchSize = 0;
};
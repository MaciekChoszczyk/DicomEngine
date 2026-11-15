#include "CudaTestKernel.cuh"
#include <cuda_runtime.h>
#include <cstdio>

__global__ void testKernel(float* data) {
	int idx = blockIdx.x * blockDim.x + threadIdx.x;
	if (idx == 0) {
		data[0] = 42.0f;
	}
}

void runCudaSmokeTest() {
	cudaDeviceProp prop{};
	int dev = 0;
	cudaGetDevice(&dev);
	cudaGetDeviceProperties(&prop, dev);

	float* d_val = nullptr;
	float h_val = 0.0f;
	cudaMalloc(&d_val, sizeof(float));

	testKernel << <1, 1 >> > (d_val);
	cudaDeviceSynchronize();

	cudaMemcpy(&h_val, d_val, sizeof(float), cudaMemcpyDeviceToHost);
	cudaFree(d_val);

	printf("[CUDA] Device: %s (CC %d.%d) | Kernel result: %.1f\n",
		prop.name, prop.major, prop.minor, h_val);
}
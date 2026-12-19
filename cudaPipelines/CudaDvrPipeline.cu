#ifdef __INTELLISENSE__
#define __CUDACC__
#define __CUDACC_VER_MAJOR__ 12
#define KERNEL_LAUNCH(grid, block, shared, stream)
#else
#define KERNEL_LAUNCH(grid, block, shared, stream) <<<grid, block, shared, stream>>>
#endif

#include <cudaPipelines/CudaDvrPipeline.h>
#include <cuda/CudaMath.cuh>
#include <device_launch_parameters.h>
#include <surface_indirect_functions.h>


namespace {
	__global__ void dvrKernel(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		cudaSurfaceObject_t outputSurface,
		uint32_t width,
		uint32_t height,
		WindowingPushConstant pc
	) {
		uint32_t x = blockIdx.x * blockDim.x + threadIdx.x;
		uint32_t y = blockIdx.y * blockDim.y + threadIdx.y;
		if (x >= width || y >= height) return;

		// Krok 1: testowy gradient UV (sprawdzamy, czy kernel w ogóle pisze do surface)
		float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
		float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);

		surf2Dwrite(make_float4(u, v, 0.2f, 1.0f), outputSurface, x * sizeof(float4), y);
	}
} // namespace

void CudaDvrPipeline::onResize(uint32_t width, uint32_t height) {

}

void CudaDvrPipeline::render(const CudaFrameContext& ctx) {
	if (ctx.outputSurface == 0 || ctx.volumeTex3D == 0 || ctx.width == 0 || ctx.height == 0) {
		return;
	}

	dim3 block(16, 8);
	dim3 grid(
		(ctx.width + block.x - 1) / block.x,
		(ctx.height + block.y - 1) / block.y
	);

	dvrKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream) (
		ctx.volumeTex3D,
		ctx.tfTex1d,
		ctx.outputSurface,
		ctx.width,
		ctx.height,
		ctx.pc
	);
};


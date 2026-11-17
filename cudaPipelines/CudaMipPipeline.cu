#ifdef __INTELLISENSE__
#define __CUDACC__
#define KERNEL_LAUNCH(grid, block, shared, stream)
#else
#define KERNEL_LAUNCH(grid, block, shared, stream) <<<grid, block, shared, stream>>>
#endif

#include <cudaPipelines/CudaMipPipeline.h>
#include <cuda_runtime.h>
#include <device_launch_parameters.h>
#include <surface_indirect_functions.h>
#include <cmath>


__global__ void testGradientKernel(cudaSurfaceObject_t surface, uint32_t width, uint32_t height, float time) {
    uint32_t x = blockIdx.x * blockDim.x + threadIdx.x;
    uint32_t y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= width || y >= height) return;

    float u = static_cast<float>(x) / static_cast<float>(width);
    float v = static_cast<float>(y) / static_cast<float>(height);

    float4 pixel = make_float4(u, v, 0.5f + 0.5f * sinf(time), 1.0f);

    surf2Dwrite(pixel, surface, x * sizeof(float4), y);
}

void CudaMipPipeline::render(const CudaFrameContext& ctx) {
    if (ctx.outputSurface == 0 || ctx.width == 0 || ctx.height == 0) return;

    dim3 block(16, 16);
    dim3 grid(
        (ctx.width + block.x - 1) / block.x,
        (ctx.height + block.y - 1) / block.y
    );

    testGradientKernel <<<grid, block, 0, ctx.stream >>> (ctx.outputSurface, ctx.width, ctx.height, ctx.time);
}
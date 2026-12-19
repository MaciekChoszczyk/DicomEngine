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

	__device__ inline bool intersectAABB(
		float3 rayOrigin,
		float3 rayDir,
		float3 bMin,
		float3 bMax,
		float& tEnter,
		float& tExit
	) {
		float3 invDir = make_float3(1.0f / rayDir.x, 1.0f / rayDir.y, 1.0f / rayDir.z);
		float3 t0 = (bMin - rayOrigin) * invDir;
		float3 t1 = (bMax - rayOrigin) * invDir;

		float3 tSmall = fminf3(t0, t1);
		float3 tBig = fmaxf3(t0, t1);

		tEnter = fmaxf(fmaxf(tSmall.x, tSmall.y), tSmall.z);
		tExit = fminf(fminf(tBig.x, tBig.y), tBig.z);
		tEnter = fmaxf(tEnter, 0.0f);

		return (tEnter <= tExit) && (tExit > 0.0f);
	}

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

		float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
		float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);

		float ndcX = u * 2.0f - 1.0f;
		float ndcY = v * 2.0f - 1.0f;

		float4 nearWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 0.0f, 1.0f));
		float4 farWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 1.0f, 1.0f));

		float3 rayOrigin = make_float3(nearWorld.x / nearWorld.w, nearWorld.y / nearWorld.w, nearWorld.z / nearWorld.w);
		float3 farPoint = make_float3(farWorld.x / farWorld.w, farWorld.y / farWorld.w, farWorld.z / farWorld.w);

		float3 rayDir = normalize3(farPoint - rayOrigin);

		float3 scale = make_float3(pc.volumeScale.x, pc.volumeScale.y, pc.volumeScale.z);
		float3 boxMin = -0.5f * scale;
		float3 boxMax = 0.5f * scale;

		float tEnter = 0.0f;
		float tExit = 0.0f;

		if (!intersectAABB(rayOrigin, rayDir, boxMin, boxMax, tEnter, tExit)) {
			surf2Dwrite(make_float4(0.0f, 0.0f, 0.0f, 1.0f), outputSurface, x * sizeof(float4), y);
			return;
		}
	
		float depthShade = 1.0f / (1.0f + tEnter * 0.5f);
		surf2Dwrite(make_float4(depthShade, depthShade, depthShade, 1.0f), outputSurface, x * sizeof(float4), y);
	}
} 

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


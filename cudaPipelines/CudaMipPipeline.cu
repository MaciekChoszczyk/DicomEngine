#ifdef __INTELLISENSE__
#define __CUDACC__
#define __CUDACC_VER_MAJOR__ 12
#define KERNEL_LAUNCH(grid, block, shared, stream)
#else
#define KERNEL_LAUNCH(grid, block, shared, stream) <<<grid, block, shared, stream>>>
#endif

#include <cudaPipelines/CudaMipPipeline.h>
#include <cuda/CudaMath.cuh>
#include <device_launch_parameters.h>
#include <texture_indirect_functions.h>
#include <surface_indirect_functions.h>

__device__ bool intersectAABB(float3 rayOrigin, float3 rayDir, float3 bMin, float3 bMax, float& tEnter, float& tExit) {
	float3 t0 = (bMin - rayOrigin) / rayDir;
	float3 t1 = (bMax - rayOrigin) / rayDir;

	float3 tSmall = fminf3(t0, t1);
	float3 tBig = fmaxf3(t0, t1);

	tEnter = fmaxf(fmaxf(tSmall.x, tSmall.y), tSmall.z);
	tExit = fminf(fminf(tBig.x, tBig.y), tBig.z);
	tEnter = fmaxf(tEnter, 0.0f);

	return tEnter <= tExit && tExit > 0.0f;
}

__device__ inline float sampleRawHU_MIP(cudaTextureObject_t volumeTex, float3 uvw, const WindowingPushConstant& pc) {
	float raw = tex3D<float>(volumeTex, uvw.x, uvw.y, uvw.z) * 65535.0f;
	if (raw > 32767.0f && pc.rescaleIntercept >= -100.0f) {
		raw -= 65536.0f;
	}
	return raw * pc.rescaleSlope + pc.rescaleIntercept;
}

__global__ void mipRaycastKernel(
	cudaTextureObject_t volumeTex,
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

	float tEnter, tExit;
	if (!intersectAABB(rayOrigin, rayDir, boxMin, boxMax, tEnter, tExit)) {
		surf2Dwrite(make_float4(0.0f, 0.0f, 0.0f, 1.0f), outputSurface, x * sizeof(float4), y);
		return;
	}

	constexpr int NUM_STEPS = 256;
	float stepSize = (tExit - tEnter) / static_cast<float>(NUM_STEPS);
	float t = tEnter;
	float maxHU = -3000.0f;

	for (int i = 0; i < NUM_STEPS; ++i) {
		float3 currentPos = rayOrigin + t * rayDir;
		float3 uvw = (currentPos - boxMin) / scale;
		uvw.y = 1.0f - uvw.y;

		float sampleVal = tex3D<float>(volumeTex, uvw.x, uvw.y, uvw.z);
		float raw = sampleVal * 65535.0f;
		if (raw >= 32768.0f) raw -= 65536.0f;

		float currentHU = sampleRawHU_MIP(volumeTex, uvw, pc);
		maxHU = fmaxf(maxHU, currentHU);

		t += stepSize;
	}

	float windowMin = pc.windowCenter - 0.5f * pc.windowWidth;
	float intensity = clampf((maxHU - windowMin) / pc.windowWidth, 0.0f, 1.0f);

	surf2Dwrite(make_float4(intensity, intensity, intensity, 1.0f), outputSurface, x * sizeof(float4), y);
}

void CudaMipPipeline::render(const CudaFrameContext& ctx) {
	if (ctx.outputSurface == 0 || ctx.volumeTex3D == 0 || ctx.width == 0 || ctx.height == 0) return;

	dim3 block(16, 16);
	dim3 grid(
		(ctx.width + block.x - 1) / block.x,
		(ctx.height + block.y - 1) / block.y
	);

	mipRaycastKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream)(
		ctx.volumeTex3D,
		ctx.outputSurface,
		ctx.width,
		ctx.height,
		ctx.pc
		);
}

void CudaMipPipeline::onResize(uint32_t width, uint32_t height) {
}
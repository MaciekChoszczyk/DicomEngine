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
#include <iostream>


namespace {

	__device__ inline bool isClippedByPlanes(float3 uvw, const WindowingPushConstant& pc) {
		uint32_t activePlanes = pc.clipFlags & 0x07u;
		if (activePlanes == 0u) {
			return false;
		}

		float3 p = make_float3(
			uvw.x * 2.0f - 1.0f,
			(1.0f - uvw.y) * 2.0f - 1.0f,
			uvw.z * 2.0f - 1.0f
		);

		bool keepBlockMode = (pc.clipFlags & 16u) != 0u;
		float sdf = keepBlockMode ? -1e5f : 1e5f;

		if (activePlanes & 1u) {
			float dX = p.x - pc.clipOffsets.x;
			sdf = keepBlockMode ? fmaxf(sdf, dX) : fminf(sdf, dX);
		}
		if (activePlanes & 2u) {
			float dY = p.y - pc.clipOffsets.y;
			sdf = keepBlockMode ? fmaxf(sdf, dY) : fminf(sdf, dY);
		}
		if (activePlanes & 4u) {
			float dZ = p.z - pc.clipOffsets.z;
			sdf = keepBlockMode ? fmaxf(sdf, dZ) : fminf(sdf, dZ);
		}

		if (pc.clipFlags & 8u) {
			sdf = -sdf;
		}

		return sdf > 0.0f;
	}
	
	__device__ inline float sampleRawHU(
		cudaTextureObject_t volumeTex,
		float3 uvw,
		const WindowingPushConstant& pc
	) {
		float raw = tex3D<float>(volumeTex, uvw.x, uvw.y, uvw.z) * 65535.0f;
		if (raw > 32767.0f && pc.rescaleIntercept >= -100.0f) {
			raw -= 65536.0f;
		}
		return raw * pc.rescaleSlope + pc.rescaleIntercept;
	}

	__global__ void buildMacroGridKernel(
		cudaTextureObject_t volumeTex,
		float* macroGrid,
		int3 gridDim,
		WindowingPushConstant pc
	) {
		int cx = blockIdx.x * blockDim.x + threadIdx.x;
		int cy = blockIdx.y * blockDim.y + threadIdx.y;
		int cz = blockIdx.z * blockDim.z + threadIdx.z;

		if (cx >= gridDim.x || cy >= gridDim.y || cz >= gridDim.z) return;

		float3 cellSize = make_float3(
			1.0f / static_cast<float>(gridDim.x),
			1.0f / static_cast<float>(gridDim.y),
			1.0f / static_cast<float>(gridDim.z)
		);

		float3 minUVW = make_float3(cx * cellSize.x, cy * cellSize.y, cz * cellSize.z);

		constexpr int SAMPLES = 12;
		float maxHU = -10000.0f;

		for (int dz = 0; dz < SAMPLES; ++dz) {
			float w = minUVW.z + (static_cast<float>(dz) + 0.5f) / SAMPLES * cellSize.z;
			for (int dy = 0; dy < SAMPLES; ++dy) {
				float v = minUVW.y + (static_cast<float>(dy) + 0.5f) / SAMPLES * cellSize.y;
				for (int dx = 0; dx < SAMPLES; ++dx) {
					float u = minUVW.x + (static_cast<float>(dx) + 0.5f) / SAMPLES * cellSize.x;
					float hu = sampleRawHU(volumeTex, make_float3(u, v, w), pc);
					if (hu > maxHU) {
						maxHU = hu;
					}
				}
			}
		}
		int idx = (cz * gridDim.y + cy) * gridDim.x + cx;
		macroGrid[idx] = maxHU;
	}


	__device__ inline float hash21(uint32_t x, uint32_t y) {
		uint32_t h = x * 374761393u + y * 668265263u;
		h = (h ^ (h >> 13u)) * 1274126177u;
		h = h ^ (h >> 16u);
		return static_cast<float>(h) * (1.0f / 4294967296.0f);
	}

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
		WindowingPushConstant pc,
		const float* macroGrid,
		int3 gridDim
	) {
		uint32_t x = blockIdx.x * blockDim.x + threadIdx.x;
		uint32_t y = blockIdx.y * blockDim.y + threadIdx.y;
		if (x >= width || y >= height) return;

		float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
		float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);

		float ndcX = u * 2.0f - 1.0f;
		float ndcY = v * 2.0f - 1.0f;

		float4 nearWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 0.0f, 1.0f));

		float3 rayOrigin = make_float3(pc.cameraPos.x, pc.cameraPos.y, pc.cameraPos.z);
		float4 farWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 1.0f, 1.0f));
		float3 farPoint = make_float3(farWorld.x / farWorld.w, farWorld.y / farWorld.w, farWorld.z / farWorld.w);
		float3 rayDir = normalize3(farPoint - rayOrigin);

		float3 scale = make_float3(pc.volumeScale.x, pc.volumeScale.y, pc.volumeScale.z);
		float3 boxMin = -0.5f * scale;
		float3 boxMax = 0.5f * scale;

		float tEnter = 0.0f;
		float tExit = 0.0f;

		if (!intersectAABB(rayOrigin, rayDir, boxMin, boxMax, tEnter, tExit)) {
			surf2Dwrite(make_float4(0.0f, 0.0f, 0.0f, 0.0f), outputSurface, x * sizeof(float4), y); // 0 alpha for vr passthrough
			return;
		}

		float stepSize = 0.004f;
		int maxSteps = 512;

		float safeWidth = fmaxf(pc.windowWidth, 1.0f);
		float windowMin = pc.windowCenter - 0.5f * safeWidth;

		float3 accColor = make_float3(0.0f, 0.0f, 0.0f);
		float accAlpha = 0.0f;

		float jitter = hash21(x, y);
		float t = tEnter + jitter * stepSize;

		float3 uvwDir = make_float3(
			rayDir.x / scale.x,
			-rayDir.y / scale.y, // minus, bo odwracamy oś Y!
			rayDir.z / scale.z
		);

		float3 invUvwDir = make_float3(
			(fabsf(uvwDir.x) > 1e-8f) ? (1.0f / uvwDir.x) : 1e30f,
			(fabsf(uvwDir.y) > 1e-8f) ? (1.0f / uvwDir.y) : 1e30f,
			(fabsf(uvwDir.z) > 1e-8f) ? (1.0f / uvwDir.z) : 1e30f
		);

		float3 cellSize = make_float3(
			1.0f / static_cast<float>(gridDim.x),
			1.0f / static_cast<float>(gridDim.y),
			1.0f / static_cast<float>(gridDim.z)
		);

		const float opacityScale = stepSize * 128.0f;

		float tPlane = -1.0f;
		if (pc.clipPlanePos.w > 0.5f) {
			float3 planePos = make_float3(pc.clipPlanePos.x, pc.clipPlanePos.y, pc.clipPlanePos.z);
			float3 planeNormal = make_float3(pc.clipPlaneNormal.x, pc.clipPlaneNormal.y, pc.clipPlaneNormal.z);
			float denom = rayDir.x * planeNormal.x + rayDir.y * planeNormal.y + rayDir.z * planeNormal.z;
			if (fabsf(denom) > 1e-6f) {
				float3 p0o = planePos - rayOrigin;
				float hitT = (p0o.x * planeNormal.x + p0o.y * planeNormal.y + p0o.z * planeNormal.z) / denom;
				if (hitT >= tEnter && hitT <= tExit) {
					tPlane = hitT;
				}
			}
		}


		for (int i = 0; i < maxSteps; ++i) {
			if (t > tExit || accAlpha >= 0.99f) {
				break;
			}

			float3 pos = rayOrigin + rayDir * t;

			if (pc.clipPlanePos.w > 0.5f) {
				float3 planePos = make_float3(pc.clipPlanePos.x, pc.clipPlanePos.y, pc.clipPlanePos.z);
				float3 planeNormal = make_float3(pc.clipPlaneNormal.x, pc.clipPlaneNormal.y, pc.clipPlaneNormal.z);
				float3 diff = pos - planePos;
				float dist = diff.x * planeNormal.x + diff.y * planeNormal.y + diff.z * planeNormal.z;
				if (dist > 0.0f) {
					t += stepSize;
					continue;
				}
			}

			float3 uvw = (pos - boxMin) / scale;
			uvw.y = 1.0f - uvw.y;

			if (isClippedByPlanes(uvw, pc)) {
				t += stepSize;
				continue;
			}

			int cx = min(max(static_cast<int>(uvw.x * gridDim.x), 0), gridDim.x - 1);
			int cy = min(max(static_cast<int>(uvw.y * gridDim.y), 0), gridDim.y - 1);
			int cz = min(max(static_cast<int>(uvw.z * gridDim.z), 0), gridDim.z - 1);

			int cellIdx = (cz * gridDim.y + cy) * gridDim.x + cx;
			float cellMaxHU = macroGrid[cellIdx];

			if (cellMaxHU < windowMin) {
				float nextU = (uvwDir.x > 0.0f ? static_cast<float>(cx + 1) : static_cast<float>(cx)) * cellSize.x;
				float nextV = (uvwDir.y > 0.0f ? static_cast<float>(cy + 1) : static_cast<float>(cy)) * cellSize.y;
				float nextW = (uvwDir.z > 0.0f ? static_cast<float>(cz + 1) : static_cast<float>(cz)) * cellSize.z;

				// Ile "t" (w przestrzeni świata) dzieli nas od każdej z trzech ścianek?
				float dtX = (uvwDir.x != 0.0f && fabsf(uvwDir.x) > 1e-8f) ? (nextU - uvw.x) * invUvwDir.x : 1e30f;
				float dtY = (uvwDir.y != 0.0f && fabsf(uvwDir.y) > 1e-8f) ? (nextV - uvw.y) * invUvwDir.y : 1e30f;
				float dtZ = (uvwDir.z != 0.0f && fabsf(uvwDir.z) > 1e-8f) ? (nextW - uvw.z) * invUvwDir.z : 1e30f;

				// Wybieramy NAJBLIŻSZĄ ściankę wyjścia z kostki
				float dtExit = fminf(fminf(dtX, dtY), dtZ);

				// Skok za krawędź kostki (+ mały epsilon, żeby nie utknąć w tej samej komórce)
				t += fmaxf(dtExit, 0.0f) + 1e-4f + jitter * stepSize;
				continue;
			}

			float hu = sampleRawHU(volumeTex, uvw, pc);

			if (hu >= windowMin) {
				float normHU = clampf((hu - windowMin) / safeWidth, 0.0f, 1.0f);
				float4 tf = tex1D<float4>(tfTex, normHU);

				if (tf.w > 0.001f) {
					float alpha = clampf(tf.w * opacityScale, 0.0f, 1.0f);
					float weight = (1.0f - accAlpha) * alpha;

					accColor.x += weight * tf.x;
					accColor.y += weight * tf.y;
					accColor.z += weight * tf.z;
					accAlpha += weight;
				}
			}

			t += stepSize;
		}

		if (tPlane > 0.0f) {
			accColor.x = accColor.x * 0.85f + 0.05f;
			accColor.y = accColor.y * 0.85f + 0.25f;
			accColor.z = accColor.z * 0.85f + 0.45f;
		}
		surf2Dwrite(make_float4(accColor.x, accColor.y, accColor.z, accAlpha), outputSurface, x * sizeof(float4), y);
	}
} 

void CudaDvrPipeline::onResize(uint32_t width, uint32_t height) {

}

CudaDvrPipeline::~CudaDvrPipeline() {
	if (d_macroGrid != nullptr) {
		cudaFree(d_macroGrid);
		d_macroGrid = nullptr;
	}
}

void CudaDvrPipeline::render(const CudaFrameContext& ctx) {
	if (ctx.outputSurface == 0 || ctx.volumeTex3D == 0 || ctx.width == 0 || ctx.height == 0) {
		return;
	}

	if (cachedVolumeTex != ctx.volumeTex3D ||
		cachedSlope != ctx.pc.rescaleSlope ||
		cachedIntercept != ctx.pc.rescaleIntercept ||
		d_macroGrid == nullptr) {
		rebuildMacroGrid(ctx);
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
		ctx.pc,
		d_macroGrid,
		macroGridDim
	);

};

void CudaDvrPipeline::rebuildMacroGrid(const CudaFrameContext& ctx) {
	if (d_macroGrid == nullptr) {
		macroGridDim = make_int3(32, 32, 32); // 32 768 kostek = ~128 KB (mieści się w L2!)
		size_t totalCells = static_cast<size_t>(macroGridDim.x) * macroGridDim.y * macroGridDim.z;
		cudaMalloc(&d_macroGrid, totalCells * sizeof(float));
	}


	dim3 block(4, 4, 4);
	dim3 grid(
		(macroGridDim.x + block.x - 1) / block.x,
		(macroGridDim.y + block.y - 1) / block.y,
		(macroGridDim.z + block.z - 1) / block.z
	);

	buildMacroGridKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream)(
		ctx.volumeTex3D,
		d_macroGrid,
		macroGridDim,
		ctx.pc
		);


	//
	cachedVolumeTex = ctx.volumeTex3D;
	cachedSlope = ctx.pc.rescaleSlope;
	cachedIntercept = ctx.pc.rescaleIntercept;
	//

}

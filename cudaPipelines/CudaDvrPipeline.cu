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

	__device__ inline float3 computeTetraGradient(
		cudaTextureObject_t volumeTex,
		float3 uvw,
		float eps,
		float3 scale,
		const WindowingPushConstant& pc
	) {
		float k0 = sampleRawHU(volumeTex, make_float3(uvw.x + eps, uvw.y - eps, uvw.z - eps), pc);
		float k1 = sampleRawHU(volumeTex, make_float3(uvw.x - eps, uvw.y - eps, uvw.z + eps), pc);
		float k2 = sampleRawHU(volumeTex, make_float3(uvw.x - eps, uvw.y + eps, uvw.z - eps), pc);
		float k3 = sampleRawHU(volumeTex, make_float3(uvw.x + eps, uvw.y + eps, uvw.z + eps), pc);

		float gx = (k0 - k1 - k2 + k3);
		float gy = (-k0 - k1 + k2 + k3);
		float gz = (-k0 + k1 - k2 + k3);

		return make_float3(-gx / scale.x, gy / scale.y, -gz / scale.z);
	}

	__device__ inline float computeVolumetricShadow(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float3 startUVW,
		float3 lightDirWorld,
		float baseStepUVW,
		float3 scale,
		const WindowingPushConstant& pc,
		float windowMin,
		float windowMax,
		float safeWidth
	) {
		float3 lightDirUVW = normalize3(make_float3(
			lightDirWorld.x / scale.x,
			-lightDirWorld.y / scale.y,
			lightDirWorld.z / scale.z
		));

		float opticalDepth = 0.0f;
		float shadowStep = baseStepUVW * 2.0f;
		float3 p = startUVW + lightDirUVW * shadowStep;

		for (int s = 0; s < 4; ++s) {
			if (p.x < 0.0f || p.x > 1.0f || p.y < 0.0f || p.y > 1.0f || p.z < 0.0f || p.z > 1.0f) {
				break;
			}
			float shHU = sampleRawHU(volumeTex, p, pc);
			if (shHU >= windowMin && shHU <= windowMax) {
				float shNorm = clampf((shHU - windowMin) / safeWidth, 0.0f, 1.0f);
				float ext = tex1D<float4>(tfTex, shNorm).w;
				if (ext > 0.01f) {
					float isBone = clampf((shHU - 160.0f) / 190.0f, 0.0f, 1.0f);
					opticalDepth += ext * (0.1f + 0.4f * isBone);
				}
			}
			p = p + lightDirUVW * shadowStep;
			shadowStep *= 1.5f;
		}
		return expf(-opticalDepth * 2.2f);
	}

	__device__ inline float3 acesToneMapping(float3 x) {
		const float a = 2.51f, b = 0.03f, c = 2.43f, d = 0.59f, e = 0.14f;
		return make_float3(
			clampf((x.x * (a * x.x + b)) / (x.x * (c * x.x + d) + e), 0.0f, 1.0f),
			clampf((x.y * (a * x.y + b)) / (x.y * (c * x.y + d) + e), 0.0f, 1.0f),
			clampf((x.z * (a * x.z + b)) / (x.z * (c * x.z + d) + e), 0.0f, 1.0f)
		);
	}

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

	__device__ inline void blendClipFrame(float3& accColor, float& accAlpha, float frameAlpha) {
		if (frameAlpha > 0.0f) {
			const float3 frameColor = make_float3(0.15f, 0.75f, 1.0f);
			accColor.x = accColor.x * (1.0f - frameAlpha) + frameColor.x * frameAlpha;
			accColor.y = accColor.y * (1.0f - frameAlpha) + frameColor.y * frameAlpha;
			accColor.z = accColor.z * (1.0f - frameAlpha) + frameColor.z * frameAlpha;
			accAlpha = fmaxf(accAlpha, frameAlpha);
		}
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
		float4 farWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 1.0f, 1.0f));

		float3 rayOrigin = make_float3(nearWorld.x / nearWorld.w, nearWorld.y / nearWorld.w, nearWorld.z / nearWorld.w);
		float3 farPoint = make_float3(farWorld.x / farWorld.w, farWorld.y / farWorld.w, farWorld.z / farWorld.w);
		float3 rayDir = normalize3(farPoint - rayOrigin);

		float3 scale = make_float3(pc.volumeScale.x, pc.volumeScale.y, pc.volumeScale.z);
		float3 boxMin = make_float3(-0.5f * scale.x, -0.5f * scale.y, -0.5f * scale.z);
		float3 boxMax = make_float3(0.5f * scale.x, 0.5f * scale.y, 0.5f * scale.z);

		// Compute clip-plane outline frame before AABB test so it's visible outside the volume too
		float planeFrameAlpha = 0.0f;
		if (pc.clipPlanePos.w > 0.5f) {
			float3 planePos = make_float3(pc.clipPlanePos.x, pc.clipPlanePos.y, pc.clipPlanePos.z);
			float3 planeN = normalize3(make_float3(pc.clipPlaneNormal.x, pc.clipPlaneNormal.y, pc.clipPlaneNormal.z));
			float denom = dot3(rayDir, planeN);
			if (fabsf(denom) > 1e-6f) {
				float hitT = dot3(planePos - rayOrigin, planeN) / denom;
				if (hitT > 0.0f) {
					float3 hitP = rayOrigin + rayDir * hitT;
					float3 rel = hitP - planePos;

					float3 upRef = (fabsf(planeN.y) < 0.9f) ? make_float3(0.0f, 1.0f, 0.0f) : make_float3(1.0f, 0.0f, 0.0f);
					float3 uAxis = normalize3(cross3(upRef, planeN));
					float3 vAxis = cross3(planeN, uAxis);

					float halfSize = 0.55f * fmaxf(scale.x, fmaxf(scale.y, scale.z));
					float border = 0.008f;

					float ax = fabsf(dot3(rel, uAxis));
					float ay = fabsf(dot3(rel, vAxis));

					bool inOuter = (ax <= halfSize) && (ay <= halfSize);
					bool inInner = (ax <= halfSize - border) && (ay <= halfSize - border);
					if (inOuter && !inInner) {
						planeFrameAlpha = 0.85f;
					}
				}
			}
		}

		float3 accColor = make_float3(0.0f, 0.0f, 0.0f);
		float accAlpha = 0.0f;

		float tEnter = 0.0f;
		float tExit = 0.0f;
		if (!intersectAABB(rayOrigin, rayDir, boxMin, boxMax, tEnter, tExit)) {
			blendClipFrame(accColor, accAlpha, planeFrameAlpha);
			surf2Dwrite(make_float4(accColor.x, accColor.y, accColor.z, accAlpha), outputSurface, x * sizeof(float4), y);
			return;
		}

		// Analytic clip-plane trimming (clean cut with no white cross-section fill)
		if (pc.clipPlanePos.w > 0.5f) {
			float3 planePos = make_float3(pc.clipPlanePos.x, pc.clipPlanePos.y, pc.clipPlanePos.z);
			float3 planeNormal = normalize3(make_float3(pc.clipPlaneNormal.x, pc.clipPlaneNormal.y, pc.clipPlaneNormal.z));

			float3 pEnter = rayOrigin + rayDir * tEnter;
			float3 pExit = rayOrigin + rayDir * tExit;
			float dEnter = dot3(pEnter - planePos, planeNormal);
			float dExit = dot3(pExit - planePos, planeNormal);

			if (dEnter > 0.0f && dExit > 0.0f) {
				blendClipFrame(accColor, accAlpha, planeFrameAlpha);
				surf2Dwrite(make_float4(accColor.x, accColor.y, accColor.z, accAlpha), outputSurface, x * sizeof(float4), y);
				return;
			}

			float denom = dot3(rayDir, planeNormal);
			if (fabsf(denom) > 1e-6f) {
				float hitT = dot3(planePos - rayOrigin, planeNormal) / denom;
				if (dEnter > 0.0f) {
					tEnter = fmaxf(tEnter, hitT);
				} else if (dExit > 0.0f) {
					tExit = fminf(tExit, hitT);
				}
			}
		}

		constexpr int NUM_STEPS = 512;
		float3 extent = boxMax - boxMin;
		float maxExtent = sqrtf(dot3(extent, extent));
		float stepSize = maxExtent / static_cast<float>(NUM_STEPS);
		float baseStepUVW = 1.0f / static_cast<float>(NUM_STEPS);

		float safeWidth = fmaxf(pc.windowWidth, 1.0f);
		float windowMin = pc.windowCenter - 0.5f * safeWidth;
		float windowMax = pc.windowCenter + 0.5f * safeWidth;

		float jitter = hash21(x, y);
		float t = tEnter + jitter * stepSize;

		float3 uvwDir = make_float3(
			rayDir.x / scale.x,
			-rayDir.y / scale.y,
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

		float3 viewDir = make_float3(-rayDir.x, -rayDir.y, -rayDir.z);
		float3 camRight = normalize3(cross3(viewDir, make_float3(0.0f, 1.0f, 0.001f)));
		float3 camUp = cross3(camRight, viewDir);

		float3 keyLightDir = normalize3(viewDir * 0.45f + camRight * 0.55f + camUp * 0.70f);
		float3 fillLightDir = normalize3(viewDir * 0.60f - camRight * 0.70f - camUp * 0.30f);
		float3 halfVec = normalize3(keyLightDir + viewDir);

		const float refStep = 1.0f / 512.0f;

		for (int i = 0; i < NUM_STEPS; ++i) {
			if (t > tExit || accAlpha >= 0.99f) {
				break;
			}

			float3 pos = rayOrigin + rayDir * t;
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

				float dtX = (fabsf(uvwDir.x) > 1e-8f) ? (nextU - uvw.x) * invUvwDir.x : 1e30f;
				float dtY = (fabsf(uvwDir.y) > 1e-8f) ? (nextV - uvw.y) * invUvwDir.y : 1e30f;
				float dtZ = (fabsf(uvwDir.z) > 1e-8f) ? (nextW - uvw.z) * invUvwDir.z : 1e30f;

				float dtExit = fminf(fminf(dtX, dtY), dtZ);
				float skipDist = fmaxf(dtExit, 0.0f) + 1e-4f;
				float skipSteps = floorf(skipDist / stepSize) + 1.0f;
				t += skipSteps * stepSize;
				continue;
			}

			float hu = sampleRawHU(volumeTex, uvw, pc);

			if (hu >= windowMin && hu <= windowMax) {
				float normHU = clampf((hu - windowMin) / safeWidth, 0.0f, 1.0f);
				float4 tf = tex1D<float4>(tfTex, normHU);

				if (tf.w > 0.002f) {
					float boneMask = clampf((hu - 200.0f) / 300.0f, 0.0f, 1.0f);
					float roughness = 0.45f * (1.0f - boneMask) + 0.14f * boneMask;
					float sssAmount = 0.70f * (1.0f - boneMask) + 0.05f * boneMask;

					float3 grad = computeTetraGradient(volumeTex, uvw, 0.0025f, scale, pc);
					float gradMag = sqrtf(dot3(grad, grad));
					float3 normal = (gradMag > 1e-4f) ? (grad * (1.0f / gradMag)) : viewDir;

					// Match PathTrace: suppress flat background/air, keep sharp boundaries
					float edgeNorm = (gradMag / safeWidth) * 22.0f;
					float surfaceFactor = clampf(edgeNorm, 0.0f, 1.0f);
					float edgeModulation = 0.05f + 0.95f * surfaceFactor;

					// Beer-Lambert exponential alpha correction + edgeModulation
					float sampleAlpha = 1.0f - powf(fmaxf(1.0f - tf.w, 0.0001f), stepSize / refStep);
					sampleAlpha = clampf(sampleAlpha * edgeModulation, 0.0f, 1.0f);

					float shadow = 1.0f;
					if ((1.0f - accAlpha) * sampleAlpha > 0.015f) {
						shadow = computeVolumetricShadow(
							volumeTex, tfTex, uvw, keyLightDir, baseStepUVW, scale, pc, windowMin, windowMax, safeWidth
						);
					}

					float cavityAO = clampf(0.40f + 0.60f * shadow, 0.25f, 1.0f);

					float NdotL = fabsf(dot3(normal, keyLightDir));
					float wrap = sssAmount * 0.45f;
					float diffKey = fmaxf(0.0f, (NdotL + wrap) / (1.0f + wrap));
					float diffFill = fabsf(dot3(normal, fillLightDir)) * 0.28f;

					float NdotH = fabsf(dot3(normal, halfVec));
					float specPow = 20.0f + (80.0f - 20.0f) * (1.0f - roughness);
					float specStr = (0.15f + 0.40f * boneMask) * clampf(gradMag / 100.0f, 0.0f, 1.0f);
					float specVal = powf(NdotH, specPow) * specStr * shadow;
					float3 specular = make_float3(1.0f, 0.98f, 0.94f) * specVal;

					float NdotV = clampf(fabsf(dot3(normal, viewDir)), 0.0f, 1.0f);
					float fresnel = powf(1.0f - NdotV, 3.5f);
					float3 rimLight = make_float3(0.85f, 0.90f, 1.0f) * (fresnel * 0.22f * cavityAO);

					float3 albedo = powf3(make_float3(
						clampf(tf.x, 0.0f, 1.0f),
						clampf(tf.y, 0.0f, 1.0f),
						clampf(tf.z, 0.0f, 1.0f)
					), 2.2f);
					float3 sssColor = make_float3(0.90f, 0.18f, 0.10f) * (diffKey * sssAmount * 0.35f * shadow);
					float3 ambient = make_float3(
						albedo.x * 0.20f * cavityAO,
						albedo.y * 0.18f * cavityAO,
						albedo.z * 0.22f * cavityAO
					);
					float3 direct = albedo * (diffKey * shadow * 0.85f + diffFill * cavityAO);
					float3 sssTerm = make_float3(sssColor.x * albedo.x, sssColor.y * albedo.y, sssColor.z * albedo.z);
					float3 litColor = ambient + direct + sssTerm + specular + rimLight;

					float weight = (1.0f - accAlpha) * sampleAlpha;
					accColor = accColor + litColor * weight;
					accAlpha += weight;
				}
			}

			t += stepSize;
		}

		accColor = acesToneMapping(accColor * 1.15f);
		accColor = powf3(accColor, 1.0f / 2.2f);
		blendClipFrame(accColor, accAlpha, planeFrameAlpha);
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

	dvrKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream)(
		ctx.volumeTex3D,
		ctx.tfTex1d,
		ctx.outputSurface,
		ctx.width,
		ctx.height,
		ctx.pc,
		d_macroGrid,
		macroGridDim
		);
}

void CudaDvrPipeline::rebuildMacroGrid(const CudaFrameContext& ctx) {
	if (d_macroGrid == nullptr) {
		macroGridDim = make_int3(32, 32, 32); // 32 768 cells = ~128 KB (fits in L2)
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

	cachedVolumeTex = ctx.volumeTex3D;
	cachedSlope = ctx.pc.rescaleSlope;
	cachedIntercept = ctx.pc.rescaleIntercept;
}

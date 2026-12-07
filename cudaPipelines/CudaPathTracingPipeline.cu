#ifdef __INTELLISENSE__
#define __CUDACC__
#define __CUDACC_VER_MAJOR__ 12
#define KERNEL_LAUNCH(grid, block, shared, stream)
#else
#define KERNEL_LAUNCH(grid, block, shared, stream) <<<grid, block, shared, stream>>>
#endif

#include <cudaPipelines/CudaPathTracingPipeline.h>
#include <cuda/CudaMath.cuh>
#include <device_launch_parameters.h>
#include <texture_indirect_functions.h>
#include <surface_indirect_functions.h>
#include <stdexcept>
#include <string>

namespace {
	void checkCudaPt(cudaError_t err, const char* msg) {
		if (err != cudaSuccess) {
			throw std::runtime_error(std::string(msg) + ": " + cudaGetErrorString(err));
		}
	}

	__device__ inline uint32_t pcgHash(uint32_t& state) {
		state = state * 747796405u + 2891336453u;
		uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
		return (word >> 22u) ^ word;
	}

	__device__ inline bool intersectAABB(float3 rayOrigin, float3 rayDir, float3 bMin, float3 bMax, float& tEnter, float& tExit) {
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

	__device__ inline float randFloat(uint32_t& seed) {
		return static_cast<float>(pcgHash(seed)) * (1.0f / 4294967296.0f);
	}

	__device__ inline float3 acesToneMap(float3 x) {
		const float a = 2.51f;
		const float b = 0.03f;
		const float c = 2.43f;
		const float d = 0.59f;
		const float e = 0.14f;
		float3 num = x * (a * x + make_float3(b, b, b));
		float3 den = x * (c * x + make_float3(d, d, d)) + make_float3(e, e, e);
		return make_float3(
			clampf(num.x / den.x, 0.0f, 1.0f),
			clampf(num.y / den.y, 0.0f, 1.0f),
			clampf(num.z / den.z, 0.0f, 1.0f)
		);
	}

	struct TissueSample {
		float extinction;   // sigma_t: gęstość optyczna (jak szybko pochłania/odbija światło)
		float3 albedo;      // kolor rozpraszania w przestrzeni liniowej
		float3 normal;      // wektor normalny powierzchni (z gradientu gęstości)
		float surfaceFactor;// 0.0 = jednorodny miąższ (objętość), 1.0 = ostra granica (powierzchnia)
	};

	__device__ inline float sampleRawHU(cudaTextureObject_t volumeTex, float3 uvw, const WindowingPushConstant& pc) {
		float raw = tex3D<float>(volumeTex, uvw.x, uvw.y, uvw.z) * 65535.0f;
		if (raw > 32767.0f && pc.rescaleIntercept >= -100.0f) {
			raw -= 65536.0f;
		}
		return raw * pc.rescaleSlope + pc.rescaleIntercept;
	}

	__device__ inline bool applyDomainMorph(float3& uvw, const WindowingPushConstant& pc) {
		// Bity 8, 10, 11 (256u = Donut, 1024u = DNA Twist, 2048u = Spherize)
		uint32_t morphMode = pc.clipFlags & (256u | 1024u | 2048u);
		if (morphMode == 0u || pc.morphFactor <= 0.0001f) {
			return true;
		}

		float t = clampf(pc.morphFactor, 0.0f, 1.0f);
		t = t * t * (3.0f - 2.0f * t); // smoothstep

		float3 p = make_float3(
			uvw.x * 2.0f - 1.0f,
			(1.0f - uvw.y) * 2.0f - 1.0f,
			uvw.z * 2.0f - 1.0f
		);

		float3 targetUVW = uvw;

		if (morphMode & 256u) {
			// 1. DONUT (Torus) — promienie dobrane tak, by rogi (1.41 * 0.26 + 0.44 = 0.80 < 1.0) nie uciekały za AABB!
			const float majorR = 0.44f;
			const float minorR = 0.26f;

			float angle = atan2f(p.z, p.x);
			float ringDist = sqrtf(p.x * p.x + p.z * p.z) - majorR;

			targetUVW = make_float3(
				(ringDist / (2.0f * minorR)) + 0.5f,
				1.0f - ((p.y / (2.0f * minorR)) + 0.5f),
				(angle / 6.2831853f) + 0.5f
			);
		} else if (morphMode & 1024u) {
			// 2. DNA TWIST — skręcenie wolumenu o 360 stopni wzdłuż wysokości Y
			float twistAngle = p.y * 3.14159265f;
			float c = cosf(twistAngle);
			float s = sinf(twistAngle);
			// Lekkie zwężenie (1.38f), żeby obracające się rogi nie zahaczyły o ściany AABB
			float rx = (p.x * c - p.z * s) * 1.38f;
			float rz = (p.x * s + p.z * c) * 1.38f;

			targetUVW = make_float3(
				rx * 0.5f + 0.5f,
				1.0f - (p.y * 0.5f + 0.5f),
				rz * 0.5f + 0.5f
			);
		} else if (morphMode & 2048u) {
			// 3. SPHERIZE — zwinięcie skanu w idealną kulę zawieszoną wewnątrz AABB
			float r = length3(p);
			if (r > 1e-5f) {
				float maxAxis = fmaxf(fabsf(p.x), fmaxf(fabsf(p.y), fabsf(p.z)));
				// Mapowanie kuli na sześcian + margines bezpieczeństwa 1.15f
				float scale = (r / fmaxf(maxAxis, 1e-4f)) * 1.15f;
				float3 sp = p * scale;
				targetUVW = make_float3(
					sp.x * 0.5f + 0.5f,
					1.0f - (sp.y * 0.5f + 0.5f),
					sp.z * 0.5f + 0.5f
				);
			}
		}

		float3 warped = lerp3(uvw, targetUVW, t);

		if (warped.x < 0.0f || warped.x > 1.0f ||
			warped.y < 0.0f || warped.y > 1.0f ||
			warped.z < 0.0f || warped.z > 1.0f) {
			return false;
		}

		uvw = warped;
		return true;
	}

	__device__ inline float evalShapeSDF(float3 p, uint32_t flags, float4 offsets) {
		if (flags & 32u) {
			// TORUS ("Donut") — od razu zostawia anatomiczny pierścień (Invert drąży tunel)
			float majorR = clampf(0.45f + offsets.x * 0.40f, 0.12f, 0.85f);
			float minorR = clampf(0.22f + offsets.w * 0.18f, 0.05f, 0.45f);
			float qx = sqrtf(p.x * p.x + p.z * p.z) - majorR;
			return sqrtf(qx * qx + p.y * p.y) - minorR;
		}
		if (flags & 64u) {
			// GYROID 3D (struktura gąbczasta / metamateriał)
			float freq = clampf(6.0f + offsets.x * 5.0f, 1.5f, 14.0f);
			float thickness = clampf(0.25f + offsets.w * 0.5f, -0.4f, 0.8f);
			float3 sp = p * freq;
			float g = sinf(sp.x) * cosf(sp.y) + sinf(sp.y) * cosf(sp.z) + sinf(sp.z) * cosf(sp.x);
			return (g / freq) - (thickness / freq);
		}
		if (flags & 128u) {
			// RADIAL 360 CUT (cięcie wachlarzowe 0-360° wokół osi w środku skanu)
			// offsets.x = kąt rozwarcia wycięcia [-1..1] -> [0..360°]
			// offsets.y = obrót całego wycięcia dookoła osi [-1..1] -> [-180..180°]
			// offsets.z = przesunięcie osi obrotu w lewo/prawo (X)
			float halfSweep = clampf((offsets.x + 1.0f) * 0.5f, 0.0f, 1.0f) * 3.14159265f;
			if (halfSweep <= 0.001f) return -1.0f;
			if (halfSweep >= 3.140f) return 1.0f;

			float rotAngle = offsets.y * 3.14159265f;
			float dx = p.x - offsets.z;
			float dy = p.y;

			// Obrót układu tak, aby środek wycięcia leżał na osi +X
			float ca = cosf(rotAngle);
			float sa = sinf(rotAngle);
			float rx = dx * ca + dy * sa;
			float ry = fabsf(-dx * sa + dy * ca);

			// Dokładna odległość Euklidesowa od krawędzi sektora kątowego
			float cx = cosf(halfSweep);
			float cy = sinf(halfSweep);
			float proj = fmaxf(rx * cx + ry * cy, 0.0f);
			float ex = rx - cx * proj;
			float ey = ry - cy * proj;
			float dist = sqrtf(ex * ex + ey * ey);

			float angle = atan2f(ry, rx);
			return (angle < halfSweep) ? dist : -dist; // > 0 wewnątrz kąta (wycięte)
		}
		return -1.0f;
	}

	__device__ inline float evalPlaneClipping(
		float3 uvw,
		const WindowingPushConstant& pc,
		float3& outCutNormal
	) {
		outCutNormal = make_float3(0.0f, 1.0f, 0.0f);
		uint32_t activePlanes = pc.clipFlags & 0x07u;  // bity 0, 1, 2 (X, Y, Z)
		uint32_t activeShapes = pc.clipFlags & 0xE0u;  // bity 5, 6, 7 (32=Torus, 64=Gyroid, 128=Circular)

		if (activePlanes == 0u && activeShapes == 0u) {
			return -1.0f;
		}

		float3 p = make_float3(
			uvw.x * 2.0f - 1.0f,
			(1.0f - uvw.y) * 2.0f - 1.0f,
			uvw.z * 2.0f - 1.0f
		);

		float sdf = -1e5f;

		// 1. Tryby kształtów 3D (Torus / Gyroid / Circular Cut)
		if (activeShapes != 0u) {
			float4 off = make_float4(pc.clipOffsets.x, pc.clipOffsets.y, pc.clipOffsets.z, pc.clipOffsets.w);
			sdf = evalShapeSDF(p, pc.clipFlags, off);

			// Numeryczny gradient SDF dla gładkich odbić na ścianach cięcia
			const float eps = 0.002f;
			float gx = evalShapeSDF(make_float3(p.x + eps, p.y, p.z), pc.clipFlags, off) - sdf;
			float gy = evalShapeSDF(make_float3(p.x, p.y + eps, p.z), pc.clipFlags, off) - sdf;
			float gz = evalShapeSDF(make_float3(p.x, p.y, p.z + eps), pc.clipFlags, off) - sdf;
			float3 g = make_float3(gx, gy, gz);
			if (length3(g) > 1e-6f) {
				outCutNormal = normalize3(g);
			}
		}
		// 2. Klasyczne płaszczyzny X, Y, Z
		else {
			bool keepBlockMode = (pc.clipFlags & 16u) != 0u;
			sdf = keepBlockMode ? -1e5f : 1e5f;

			if (activePlanes & 1u) {
				float dX = p.x - pc.clipOffsets.x;
				if (keepBlockMode ? (dX > sdf) : (dX < sdf)) {
					sdf = dX;
					outCutNormal = make_float3(1.0f, 0.0f, 0.0f);
				}
			}
			if (activePlanes & 2u) {
				float dY = p.y - pc.clipOffsets.y;
				if (keepBlockMode ? (dY > sdf) : (dY < sdf)) {
					sdf = dY;
					outCutNormal = make_float3(0.0f, 1.0f, 0.0f);
				}
			}
			if (activePlanes & 4u) {
				float dZ = p.z - pc.clipOffsets.z;
				if (keepBlockMode ? (dZ > sdf) : (dZ < sdf)) {
					sdf = dZ;
					outCutNormal = make_float3(0.0f, 0.0f, 1.0f);
				}
			}
		}

		// Bit 3 (8u): Invert
		if (pc.clipFlags & 8u) {
			sdf = -sdf;
			outCutNormal = outCutNormal * -1.0f;
		}

		return sdf;
	}

	__device__ inline TissueSample sampleTissue(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float3 worldPos,
		float3 boxMin,
		float3 boxMax,
		float3 texelStep,
		const WindowingPushConstant& pc
	) {
		TissueSample sample{};
		sample.extinction = 0.0f;
		sample.albedo = make_float3(0.0f, 0.0f, 0.0f);
		sample.normal = make_float3(0.0f, 1.0f, 0.0f);
		sample.surfaceFactor = 0.0f;

		// 1. Przejście ze współrzędnych świata do współrzędnych tekstury [0, 1]
		float3 uvw = (worldPos - boxMin) / (boxMax - boxMin);
		uvw.y = 1.0f - uvw.y;

		

		if (uvw.x < 0.0f || uvw.x > 1.0f ||
			uvw.y < 0.0f || uvw.y > 1.0f ||
			uvw.z < 0.0f || uvw.z > 1.0f) {
			return sample;
		}

		if (!applyDomainMorph(uvw, pc)) {
			return sample;
		}

		float3 cutNormal;
		float clipDist = evalPlaneClipping(uvw, pc, cutNormal);
		if (clipDist > 0.0f) {
			return sample;
		}

		// 2. Odczyt HU i sprawdzenie okna (Center / Width)
		float hu = sampleRawHU(volumeTex, uvw, pc);
		float safeWidth = fmaxf(pc.windowWidth, 1.0f);
		float windowMin = pc.windowCenter - 0.5f * safeWidth;
		float windowMax = pc.windowCenter + 0.5f * safeWidth;

		if (hu < windowMin || hu > windowMax) {
			return sample;
		}

		// 3. Odczyt koloru i bazowej nieprzezroczystości z Transfer Function 1D
		float normHU = clampf((hu - windowMin) / safeWidth, 0.0f, 1.0f);
		float4 tf = tex1D<float4>(tfTex, normHU);

		// EARLY-OUT: jeśli woksel jest przezroczysty, nie marnujemy 6 odczytów na gradient!

		// 0.002
		if (tf.w < 0.002f) {
			return sample;
		}

		// 4. Obliczenie gradientu 3D (różnice centralne w osiach X, Y, Z)
		float dx = sampleRawHU(volumeTex, make_float3(uvw.x + texelStep.x, uvw.y, uvw.z), pc)
			- sampleRawHU(volumeTex, make_float3(uvw.x - texelStep.x, uvw.y, uvw.z), pc);
		float dy = sampleRawHU(volumeTex, make_float3(uvw.x, uvw.y + texelStep.y, uvw.z), pc)
			- sampleRawHU(volumeTex, make_float3(uvw.x, uvw.y - texelStep.y, uvw.z), pc);
		float dz = sampleRawHU(volumeTex, make_float3(uvw.x, uvw.y, uvw.z + texelStep.z), pc)
			- sampleRawHU(volumeTex, make_float3(uvw.x, uvw.y, uvw.z - texelStep.z), pc);

		// Normalizujemy względem windowWidth (skala niezależna od presetu CT / HiP-CT)
		// Uwaga na znak Y: oś Y w teksturze jest odwrócona (1.0 - y), więc gradient w świecie ma +dy
		float3 grad = make_float3(-dx, dy, -dz) / safeWidth;
		float gradMag = length3(grad);

		// Wektor normalny wskazuje od wnętrza tkanki na zewnątrz
		if (gradMag > 1e-5f) {
			sample.normal = grad * (1.0f / gradMag);
		}

		// Współczynnik powierzchniowości (0 = jednorodne wnętrze, 1 = wyraźna krawędź tkanki)
		sample.surfaceFactor = clampf(gradMag * 22.0f, 0.0f, 1.0f);

		// 5. GRADIENT OPACITY MODULATION:
		// Jednorodny miąższ (niski gradient) ma obniżoną ekstynkcję (brak "waty"),
		// a granice struktur (wysoki gradient) zachowują pełną ostrość.
		float edgeModulation = lerp3(
			make_float3(0.05f, 0.0f, 0.0f),
			make_float3(1.0f, 0.0f, 0.0f),
			sample.surfaceFactor
		).x;

		//edgeModulation = 1.0f;

		sample.extinction = powf(tf.w, 1.35f) * 320.0f * edgeModulation;

		// Konwersja koloru TF z przestrzeni sRGB (ImGui) do przestrzeni liniowej fizyki światła
		sample.albedo = powf3(make_float3(
			clampf(tf.x, 0.0f, 1.0f),
			clampf(tf.y, 0.0f, 1.0f),
			clampf(tf.z, 0.0f, 1.0f)
		), 2.2f);

		if ((pc.clipFlags & 0xE7u) != 0u && clipDist > -0.015f) {
			float cutBlend = clampf(1.0f - (-clipDist / 0.015f), 0.0f, 1.0f);
			sample.normal = normalize3(lerp3(sample.normal, cutNormal, cutBlend));
			sample.surfaceFactor = fmaxf(sample.surfaceFactor, cutBlend * 0.85f);
		}


		return sample;
	}

	constexpr float PI = 3.14159265359f;

	__device__ inline float3 evalStudioEnvironment(float3 rayDir) {
		float up = clampf(rayDir.y * 0.5f + 0.5f, 0.0f, 1.0f);
		float3 groundColor = make_float3(0.18f, 0.22f, 0.28f); // chłodne odbicie od podłogi
		float3 skyColor = make_float3(1.15f, 1.10f, 1.05f); // jasna, ciepła kopuła studyjna

		// Silniejszy softbox z góry-przodu, żeby od razu było widać cieniowanie 3D
		float3 softboxDir = normalize3(make_float3(0.55f, 0.75f, 0.45f));
		float softbox = powf(clampf(dot3(rayDir, softboxDir), 0.0f, 1.0f), 8.0f) * 2.5f;

		return lerp3(groundColor, skyColor, up) + make_float3(1.0f, 0.95f, 0.88f) * softbox;
	}

	__device__ inline void buildONB(float3 n, float3& tangent, float3& bitangent) {
		float sign = (n.z >= 0.0f) ? 1.0f : -1.0f;
		float a = -1.0f / (sign + n.z);
		float b = n.x * n.y * a;
		tangent = make_float3(1.0f + sign * n.x * n.x * a, sign * b, -sign * n.x);
		bitangent = make_float3(b, sign + n.y * n.y * a, -n.y);
	}

	__device__ inline float3 sampleCosineHemisphere(float3 normal, uint32_t& seed) {
		float r1 = randFloat(seed);
		float r2 = randFloat(seed);

		float phi = 2.0f * PI * r1;
		float cosTheta = sqrtf(1.0f - r2);
		float sinTheta = sqrtf(r2);

		float3 tangent, bitangent;
		buildONB(normal, tangent, bitangent);

		return normalize3(
			tangent * (cosf(phi) * sinTheta) +
			bitangent * (sinf(phi) * sinTheta) +
			normal * cosTheta
		);
	}

	__device__ inline float3 sampleHenyeyGreenstein(float3 inDir, float g, uint32_t& seed) {
		float r1 = randFloat(seed);
		float r2 = randFloat(seed);

		float cosTheta;
		if (fabsf(g) < 1e-3f) {
			cosTheta = 1.0f - 2.0f * r1;
		} else {
			float sqrTerm = (1.0f - g * g) / (1.0f - g + 2.0f * g * r1);
			cosTheta = (1.0f + g * g - sqrTerm * sqrTerm) / (2.0f * g);
		}

		float sinTheta = sqrtf(fmaxf(0.0f, 1.0f - cosTheta * cosTheta));
		float phi = 2.0f * PI * r2;

		float3 tangent, bitangent;
		buildONB(inDir, tangent, bitangent);

		return normalize3(
			tangent * (cosf(phi) * sinTheta) +
			bitangent * (sinf(phi) * sinTheta) +
			inDir * cosTheta
		);
	}

	__device__ inline bool deltaTrack(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float3 rayOrigin,
		float3 rayDir,
		float tEnter,
		float tExit,
		float sigmaMax,
		float3 boxMin,
		float3 boxMax,
		float3 texelStep,
		const WindowingPushConstant& pc,
		uint32_t& seed,
		float3& outHitPos,
		TissueSample& outHitTissue
	) {
		constexpr int MAX_TRACKING_STEPS = 512;
		float t = tEnter;
		float invSigmaMax = 1.0f / sigmaMax;

		for (int step = 0; step < MAX_TRACKING_STEPS; ++step) {
			// Losujemy wykładniczą długość kroku dla jednorodnej majoryanty sigmaMax
			float xi = fmaxf(randFloat(seed), 1e-6f);
			t -= logf(xi) * invSigmaMax;

			// Jeśli wyszliśmy poza pudełko wolumenu — brak zderzenia
			if (t >= tExit) {
				return false;
			}

			float3 pos = rayOrigin + rayDir * t;
			TissueSample tissue = sampleTissue(volumeTex, tfTex, pos, boxMin, boxMax, texelStep, pc);

			// Akceptujemy kolizję z prawdopodobieństwem sigma_t / sigmaMax (w przeciwnym razie null-collision)
			if (tissue.extinction > 0.0f && randFloat(seed) < (tissue.extinction * invSigmaMax)) {
				outHitPos = pos;
				outHitTissue = tissue;
				return true;
			}
		}

		return false;
	}

	__device__ inline float evalHenyeyGreenstein(float cosTheta, float g) {
		float g2 = g * g;
		float denom = 1.0f + g2 - 2.0f * g * cosTheta;
		return (1.0f - g2) / (4.0f * PI * denom * sqrtf(fmaxf(denom, 1e-6f)));
	}

	__device__ inline float ratioTrackShadow(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float3 shadowOrigin,
		float3 lightDir,
		float sigmaMax,
		float3 boxMin,
		float3 boxMax,
		float3 texelStep,
		const WindowingPushConstant& pc,
		uint32_t& seed
	) {
		float tEnter, tExit;
		if (!intersectAABB(shadowOrigin, lightDir, boxMin, boxMax, tEnter, tExit)) {
			return 1.0f;
		}

		// Mniejsza liczba kroków i lekko większy krok dla promieni cienia znacznie przyspiesza FPS,
		// a miękkość cieni w wolumenie ukrywa wariancję.
		constexpr int MAX_SHADOW_STEPS = 192;
		float shadowSigmaMax = sigmaMax * 0.75f;
		float invSigmaMax = 1.0f / shadowSigmaMax;

		float t = tEnter;
		float transmittance = 1.0f;

		for (int step = 0; step < MAX_SHADOW_STEPS; ++step) {
			float xi = fmaxf(randFloat(seed), 1e-6f);
			t -= logf(xi) * invSigmaMax;

			if (t >= tExit) {
				break;
			}

			float3 pos = shadowOrigin + lightDir * t;
			TissueSample tissue = sampleTissue(volumeTex, tfTex, pos, boxMin, boxMax, texelStep, pc);

			if (tissue.extinction > 0.0f) {
				// Zamiast przerywać promień zero-jedynkowo, tłumimy transmitancję o (1 - sigma_t / sigmaMax)
				float atten = clampf(1.0f - (tissue.extinction * invSigmaMax), 0.0f, 1.0f);
				transmittance *= atten;

				// Optymalizacja: jeśli cień jest już praktycznie czarny, przerywamy pętlę
				if (transmittance < 0.005f) {
					return 0.0f;
				}
			}
		}

		return transmittance;
	}

	__device__ inline float3 clampRadiance(float3 rad, float maxVal) {
		float m = fmaxf_elem(rad);
		if (m > maxVal) {
			return rad * (maxVal / m);
		}
		return rad;
	}

	__device__ inline float fresnelSchlick(float cosTheta, float f0) {
		float t = clampf(1.0f - cosTheta, 0.0f, 1.0f);
		float t2 = t * t;
		return f0 + (1.0f - f0) * (t2 * t2 * t);
	}

	__device__ inline float3 evalSurfaceBRDF(
		float3 normal,
		float3 viewDir,
		float3 lightDir,
		float3 albedo,
		float roughness
	) {
		float ndotl = fmaxf(dot3(normal, lightDir), 0.0f);
		float ndotv = fmaxf(dot3(normal, viewDir), 1e-4f);
		if (ndotl <= 0.0f) return make_float3(0.0f, 0.0f, 0.0f);

		float3 halfVec = normalize3(viewDir + lightDir);
		float ndoth = fmaxf(dot3(normal, halfVec), 0.0f);
		float vdoth = fmaxf(dot3(viewDir, halfVec), 0.0f);

		// 1. NDF: Trowbridge-Reitz GGX
		float a = roughness * roughness;
		float a2 = a * a;
		float denom = (ndoth * ndoth) * (a2 - 1.0f) + 1.0f;
		float D = a2 / (PI * denom * denom + 1e-6f);

		// 2. Geometria: Smith-Schlick GGX
		float k = (roughness + 1.0f) * (roughness + 1.0f) * 0.125f;
		float g1V = ndotv / (ndotv * (1.0f - k) + k);
		float g1L = ndotl / (ndotl * (1.0f - k) + k);
		float G = g1V * g1L;

		// 3. Fresnel (F0 = 0.04 dla tkanek/kości)
		float F = fresnelSchlick(vdoth, 0.04f);

		float spec = (D * G * F) / (4.0f * ndotv * ndotl + 1e-4f);

		// Zachowanie energii: światło odbite lustrzanie (F) nie wnika pod powierzchnię (1 - F)
		float3 diffuse = albedo * ((1.0f - F) * (1.0f / PI));
		float3 specular = make_float3(spec, spec, spec);

		return (diffuse + specular) * ndotl;
	}

	__device__ inline float3 sampleGGXReflection(
		float3 normal,
		float3 viewDir,
		float roughness,
		uint32_t& seed,
		float3& outWeight
	) {
		float r1 = randFloat(seed);
		float r2 = randFloat(seed);

		float a = roughness * roughness;
		float a2 = a * a;

		float phi = 2.0f * PI * r1;
		float cosTheta = sqrtf((1.0f - r2) / (1.0f + (a2 - 1.0f) * r2 + 1e-6f));
		float sinTheta = sqrtf(fmaxf(0.0f, 1.0f - cosTheta * cosTheta));

		float3 tangent, bitangent;
		buildONB(normal, tangent, bitangent);

		float3 halfVec = normalize3(
			tangent * (cosf(phi) * sinTheta) +
			bitangent * (sinf(phi) * sinTheta) +
			normal * cosTheta
		);

		// Odbicie wektora -viewDir względem wylosowanej mikrofasetki halfVec
		float3 lightDir = normalize3(halfVec * (2.0f * dot3(viewDir, halfVec)) - viewDir);

		float ndotl = dot3(normal, lightDir);
		float ndotv = fmaxf(dot3(normal, viewDir), 1e-4f);
		float ndoth = fmaxf(dot3(normal, halfVec), 1e-4f);
		float vdoth = fmaxf(dot3(viewDir, halfVec), 1e-4f);

		if (ndotl <= 0.0f) {
			outWeight = make_float3(0.0f, 0.0f, 0.0f);
			return lightDir;
		}

		float k = (roughness + 1.0f) * (roughness + 1.0f) * 0.125f;
		float g1V = ndotv / (ndotv * (1.0f - k) + k);
		float g1L = ndotl / (ndotl * (1.0f - k) + k);
		float G = g1V * g1L;
		float F = fresnelSchlick(vdoth, 0.04f);

		// Waga Monte Carlo po skróceniu D(h) z PDF-em próbkowania GGX
		float w = (F * G * vdoth) / (ndotv * ndoth + 1e-4f);
		outWeight = make_float3(w, w, w);
		return lightDir;
	}

	__device__ inline float3 evaluateDirectKeyLight(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float3 hitPos,
		float3 viewDir,
		const TissueSample& tissue,
		float sigmaMax,
		float3 boxMin,
		float3 boxMax,
		float3 texelStep,
		const WindowingPushConstant& pc,
		uint32_t& seed
	) {
		const float3 baseKeyDir = normalize3(make_float3(0.55f, 0.75f, 0.45f));
		const float3 keyRadiance = make_float3(4.2f, 3.95f, 3.65f);

		float3 tangent, bitangent;
		buildONB(baseKeyDir, tangent, bitangent);
		float r1 = (randFloat(seed) * 2.0f - 1.0f) * 0.06f;
		float r2 = (randFloat(seed) * 2.0f - 1.0f) * 0.06f;
		float3 lightDir = normalize3(baseKeyDir + tangent * r1 + bitangent * r2);

		// 1. Wkład powierzchniowy (dyfuzyjny zabarwiony tkanką + biały połysk GGX)
		constexpr float TISSUE_ROUGHNESS = 0.35f;
		float3 surfaceScatter = evalSurfaceBRDF(tissue.normal, viewDir, lightDir, tissue.albedo, TISSUE_ROUGHNESS);

		// 2. Wkład objętościowy (rozpraszanie podpowierzchniowe zabarwione tkanką)
		float cosTheta = dot3(viewDir * -1.0f, lightDir);
		float3 volumeScatter = tissue.albedo * evalHenyeyGreenstein(cosTheta, 0.65f);

		// Mieszamy powierzchnię i objętość zgodnie z ostrością gradientu (surfaceFactor)
		float3 scatterColor = lerp3(volumeScatter, surfaceScatter, tissue.surfaceFactor);

		if (fmaxf_elem(scatterColor) <= 1e-5f) {
			return make_float3(0.0f, 0.0f, 0.0f);
		}

		float3 shadowOrigin = hitPos + lightDir * 2e-4f;
		float visibility = ratioTrackShadow(
			volumeTex, tfTex, shadowOrigin, lightDir, sigmaMax,
			boxMin, boxMax, texelStep, pc, seed
		);

		float3 direct = keyRadiance * scatterColor * visibility;
		return clampRadiance(direct, 8.0f); // ochrona przed fireflies z NEE
	}



	__global__ void pathTraceKernel(
		cudaTextureObject_t volumeTex,
		cudaTextureObject_t tfTex,
		float4* accumBuffer,
		float4* albedoBuffer,
		float4* normalBuffer,
		uint32_t width,
		uint32_t height,
		WindowingPushConstant pc
	) {
		uint32_t x = blockIdx.x * blockDim.x + threadIdx.x;
		uint32_t y = blockIdx.y * blockDim.y + threadIdx.y;
		if (x >= width || y >= height) return;

		uint32_t pixelIdx = y * width + x;

		uint32_t seed = (x * 1973u) ^ (y * 9277u) ^ (pc.frameIndex * 26699u) ^ 0x9E3779B9u;
		pcgHash(seed);

		float3 scale = make_float3(pc.volumeScale.x, pc.volumeScale.y, pc.volumeScale.z);
		float3 boxMin = -0.5f * scale;
		float3 boxMax = 0.5f * scale;
		float3 texelStep = make_float3(1.0f / 512.0f, 1.0f / 512.0f, 1.0f / 512.0f);

		constexpr int MAX_BOUNCES = 4;
		constexpr float SIGMA_MAX = 320.0f;
		const float3 cameraBgColor = make_float3(0.0f, 0.0f, 0.0f);

		// 4 próbki na piksel podczas ruchu kamery/cięć (frameIndex == 0), 1 próbka w spoczynku
		int spp = (pc.frameIndex == 0) ? 2 : 1;

		float3 totalRadiance = make_float3(0.0f, 0.0f, 0.0f);
		float3 primaryAlbedo = make_float3(0.0f, 0.0f, 0.0f);
		float3 primaryNormal = make_float3(0.0f, 0.0f, 0.0f);

		for (int s = 0; s < spp; ++s) {
			float u = (static_cast<float>(x) + randFloat(seed)) / static_cast<float>(width);
			float v = (static_cast<float>(y) + randFloat(seed)) / static_cast<float>(height);
			float ndcX = u * 2.0f - 1.0f;
			float ndcY = v * 2.0f - 1.0f;

			float4 nearWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 0.0f, 1.0f));
			float4 farWorld = mulMat4(pc.invViewProj, make_float4(ndcX, ndcY, 1.0f, 1.0f));

			float3 rayOrigin = make_float3(nearWorld.x / nearWorld.w, nearWorld.y / nearWorld.w, nearWorld.z / nearWorld.w);
			float3 farPoint = make_float3(farWorld.x / farWorld.w, farWorld.y / farWorld.w, farWorld.z / farWorld.w);
			float3 rayDir = normalize3(farPoint - rayOrigin);

			float3 frameRadiance = make_float3(0.0f, 0.0f, 0.0f);
			float3 throughput = make_float3(1.0f, 1.0f, 1.0f);

			for (int bounce = 0; bounce < MAX_BOUNCES; ++bounce) {
				float tEnter, tExit;
				if (!intersectAABB(rayOrigin, rayDir, boxMin, boxMax, tEnter, tExit)) {
					if (bounce == 0) {
						frameRadiance = cameraBgColor;
					} else {
						frameRadiance = frameRadiance + throughput * (evalStudioEnvironment(rayDir) * 0.35f);
					}
					break;
				}

				float3 hitPos;
				TissueSample hitTissue;
				bool hit = deltaTrack(
					volumeTex, tfTex, rayOrigin, rayDir,
					tEnter, tExit, SIGMA_MAX,
					boxMin, boxMax, texelStep, pc, seed,
					hitPos, hitTissue
				);

				if (!hit) {
					if (bounce == 0) {
						frameRadiance = cameraBgColor;
					} else {
						frameRadiance = frameRadiance + throughput * (evalStudioEnvironment(rayDir) * 0.35f);
					}
					break;
				}

				// Zapisujemy Albedo i Normal pierwszego trafienia jako Guide Layers dla OptiX Denoiser
				if (bounce == 0) {
					primaryAlbedo = primaryAlbedo + hitTissue.albedo;
					primaryNormal = primaryNormal + hitTissue.normal;
				}

				float3 viewDir = rayDir * -1.0f;
				float3 directLight = evaluateDirectKeyLight(
					volumeTex, tfTex, hitPos, viewDir, hitTissue,
					SIGMA_MAX, boxMin, boxMax, texelStep, pc, seed
				);
				frameRadiance = frameRadiance + throughput * directLight;

				if (randFloat(seed) < hitTissue.surfaceFactor) {
					float ndotv = fmaxf(dot3(hitTissue.normal, viewDir), 0.0f);
					float fresnelProb = clampf(fresnelSchlick(ndotv, 0.04f) * 3.0f, 0.12f, 0.65f);

					if (randFloat(seed) < fresnelProb) {
						float3 specWeight;
						rayDir = sampleGGXReflection(hitTissue.normal, viewDir, 0.35f, seed, specWeight);
						throughput = throughput * specWeight * (1.0f / fresnelProb);
					} else {
						rayDir = sampleCosineHemisphere(hitTissue.normal, seed);
						throughput = throughput * hitTissue.albedo * (1.0f / (1.0f - fresnelProb));
					}
				} else {
					rayDir = sampleHenyeyGreenstein(rayDir, 0.65f, seed);
					throughput = throughput * hitTissue.albedo;
				}

				if (bounce >= 2) {
					float surviveProb = clampf(fmaxf_elem(throughput), 0.05f, 0.95f);
					if (randFloat(seed) > surviveProb) {
						break;
					}
					throughput = throughput * (1.0f / surviveProb);
				}

				rayOrigin = hitPos + rayDir * 1e-4f;
			}

			totalRadiance = totalRadiance + clampRadiance(frameRadiance, 12.0f);
		}

		float invSpp = 1.0f / static_cast<float>(spp);
		float3 finalSampleRadiance = totalRadiance * invSpp;

		if (pc.frameIndex == 0) {
			accumBuffer[pixelIdx] = make_float4(finalSampleRadiance.x, finalSampleRadiance.y, finalSampleRadiance.z, 1.0f);

			float3 a = primaryAlbedo * invSpp;
			albedoBuffer[pixelIdx] = make_float4(a.x, a.y, a.z, 1.0f);

			float3 n = primaryNormal * invSpp;
			if (length3(n) > 1e-5f) {
				n = normalize3(n);
			}
			normalBuffer[pixelIdx] = make_float4(n.x, n.y, n.z, 1.0f);
		} else {
			float4 prev = accumBuffer[pixelIdx];
			float weight = 1.0f / static_cast<float>(pc.frameIndex + 1u);
			float3 accumulated = lerp3(make_float3(prev.x, prev.y, prev.z), finalSampleRadiance, weight);
			accumBuffer[pixelIdx] = make_float4(accumulated.x, accumulated.y, accumulated.z, 1.0f);
		}
	}

	__global__ void toneMapKernel(
		const float4* hdrBuffer,
		cudaSurfaceObject_t outputSurface,
		uint32_t width,
		uint32_t height
	) {
		uint32_t x = blockIdx.x * blockDim.x + threadIdx.x;
		uint32_t y = blockIdx.y * blockDim.y + threadIdx.y;
		if (x >= width || y >= height) return;

		float4 hdr = hdrBuffer[y * width + x];
		float3 color = make_float3(fmaxf(hdr.x, 0.0f), fmaxf(hdr.y, 0.0f), fmaxf(hdr.z, 0.0f));

		float3 mapped = acesToneMap(color);
		mapped = powf3(mapped, 1.0f / 2.2f);

		surf2Dwrite(make_float4(mapped.x, mapped.y, mapped.z, 1.0f), outputSurface, x * sizeof(float4), y);
	}
} // namespace

CudaPathTracingPipeline::~CudaPathTracingPipeline() noexcept {
	releaseBuffers();
}

void CudaPathTracingPipeline::releaseBuffers() noexcept {
	m_denoiser.destroy();
	if (d_normalBuffer) {
		cudaFree(d_normalBuffer);
		d_normalBuffer = nullptr;
	}
	if (d_albedoBuffer) {
		cudaFree(d_albedoBuffer);
		d_albedoBuffer = nullptr;
	}
	if (d_denoisedBuffer) {
		cudaFree(d_denoisedBuffer);
		d_denoisedBuffer = nullptr;
	}
	if (d_accumBuffer) {
		cudaFree(d_accumBuffer);
		d_accumBuffer = nullptr;
	}
	m_width = 0;
	m_height = 0;
}

void CudaPathTracingPipeline::allocateBuffers(uint32_t width, uint32_t height) {
	releaseBuffers();

	size_t bufferBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * sizeof(float4);
	cudaMalloc(&d_accumBuffer, bufferBytes);
	cudaMalloc(&d_denoisedBuffer, bufferBytes);
	cudaMalloc(&d_albedoBuffer, bufferBytes);
	cudaMalloc(&d_normalBuffer, bufferBytes);

	cudaMemset(d_accumBuffer, 0, bufferBytes);
	cudaMemset(d_denoisedBuffer, 0, bufferBytes);
	cudaMemset(d_albedoBuffer, 0, bufferBytes);
	cudaMemset(d_normalBuffer, 0, bufferBytes);

	m_denoiser.init(width, height);

	m_width = width;
	m_height = height;
}

void CudaPathTracingPipeline::onResize(uint32_t width, uint32_t height) {
	if (width != m_width || height != m_height) {
		allocateBuffers(width, height);
	}
}

void CudaPathTracingPipeline::render(const CudaFrameContext& ctx) {
	if (ctx.outputSurface == 0 || ctx.volumeTex3D == 0 || ctx.width == 0 || ctx.height == 0) return;

	if (ctx.width != m_width || ctx.height != m_height || d_accumBuffer == nullptr) {
		allocateBuffers(ctx.width, ctx.height);
	}

	dim3 block(16, 8);
	dim3 grid(
		(ctx.width + block.x - 1) / block.x,
		(ctx.height + block.y - 1) / block.y
	);

	pathTraceKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream)(
		ctx.volumeTex3D,
		ctx.tfTex1d,
		d_accumBuffer,
		d_albedoBuffer,
		d_normalBuffer,
		ctx.width,
		ctx.height,
		ctx.pc
		);

	const float4* finalHdrBuffer = d_accumBuffer;
	if (m_useDenoiser && m_denoiser.isInitialized()) {
		if (m_denoiser.denoise(d_accumBuffer, d_albedoBuffer, d_normalBuffer, d_denoisedBuffer, ctx.stream)) {
			finalHdrBuffer = d_denoisedBuffer;
		}
	}

	toneMapKernel KERNEL_LAUNCH(grid, block, 0, ctx.stream)(
		finalHdrBuffer,
		ctx.outputSurface,
		ctx.width,
		ctx.height
		);
}
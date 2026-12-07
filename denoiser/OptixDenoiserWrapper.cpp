#include "OptixDenoiserWrapper.h"
#include <iostream>

#include <optix_stubs.h>
#include <optix_function_table_definition.h>

static void optixLogCallback(unsigned int level, const char* tag, const char* message, void* /*cbdata*/) {
	if (level <= 2) { // Logujemy tylko błędy i ostrzeżenia, żeby nie śmiecić w konsoli
		std::cerr << "[OptiX " << tag << " Lvl " << level << "]: " << message << std::endl;
	}
}

bool OptixDenoiserWrapper::init(uint32_t width, uint32_t height) {
	destroy(); // Bezpieczne czyszczenie przy ewentualnym resize okna

	m_width = width;
	m_height = height;

	// 1. Pobieramy istniejący kontekst CUDA utworzony przez silnik (nie tworzymy nowego!)
	if (cuCtxGetCurrent(&m_cudaContext) != CUDA_SUCCESS || m_cudaContext == nullptr) {
		// Fallback: jeśli kontekst nie był jeszcze przypięty do wątku, wymuszamy inicjalizację Runtime API
		cudaFree(0);
		if (cuCtxGetCurrent(&m_cudaContext) != CUDA_SUCCESS || m_cudaContext == nullptr) {
			std::cerr << "[Denoiser] Brak aktywnego kontekstu CUDA!" << std::endl;
			return false;
		}
	}

	// 2. Ładujemy tablicę funkcji sterownika OptiX (nvoptix.dll)
	OptixResult res = optixInit();
	if (res != OPTIX_SUCCESS) {
		std::cerr << "[Denoiser] Blad optixInit: " << res << std::endl;
		return false;
	}

	OptixDeviceContextOptions options = {};
	options.logCallbackFunction = optixLogCallback;
	options.logCallbackLevel = 2;

	if (optixDeviceContextCreate(m_cudaContext, &options, &m_optixContext) != OPTIX_SUCCESS) {
		std::cerr << "[Denoiser] Blad optixDeviceContextCreate." << std::endl;
		return false;
	}

	// 3. Model HDR (przestrzenny U-Net dla liniowej radiancji bez wektorów ruchu)
	OptixDenoiserOptions denoiserOpts = {};
	denoiserOpts.guideAlbedo = 1;
	denoiserOpts.guideNormal = 1;

	if (optixDenoiserCreate(m_optixContext, OPTIX_DENOISER_MODEL_KIND_HDR, &denoiserOpts, &m_denoiser) != OPTIX_SUCCESS) {
		std::cerr << "[Denoiser] Blad optixDenoiserCreate." << std::endl;
		return false;
	}

	// 4. Alokacja pamięci roboczej (State + Scratch) w VRAM dla danej rozdzielczości
	OptixDenoiserSizes sizes = {};
	optixDenoiserComputeMemoryResources(m_denoiser, m_width, m_height, &sizes);
	m_stateSize = sizes.stateSizeInBytes;
	m_scratchSize = sizes.withoutOverlapScratchSizeInBytes;

	cudaMalloc(reinterpret_cast<void**>(&m_d_state), m_stateSize);
	cudaMalloc(reinterpret_cast<void**>(&m_d_scratch), m_scratchSize);

	if (optixDenoiserSetup(m_denoiser, nullptr, m_width, m_height,
		m_d_state, m_stateSize, m_d_scratch, m_scratchSize) != OPTIX_SUCCESS) {
		std::cerr << "[Denoiser] Blad optixDenoiserSetup." << std::endl;
		return false;
	}

	cudaDeviceSynchronize();

	std::cout << "[Denoiser] OptiX HDR Denoiser gotowy ("
		<< m_width << "x" << m_height
		<< ", VRAM: " << ((m_stateSize + m_scratchSize) / (1024 * 1024)) << " MB)" << std::endl;

	return true;
}

OptixDenoiserWrapper::~OptixDenoiserWrapper() {
	destroy();
}

void OptixDenoiserWrapper::destroy() {
	if (m_d_scratch) { cudaFree(reinterpret_cast<void*>(m_d_scratch)); m_d_scratch = 0; }
	if (m_d_state) { cudaFree(reinterpret_cast<void*>(m_d_state));   m_d_state = 0; }

	if (m_denoiser) {
		optixDenoiserDestroy(m_denoiser);
		m_denoiser = nullptr;
	}
	if (m_optixContext) {
		optixDeviceContextDestroy(m_optixContext);
		m_optixContext = nullptr;
	}
	// Uwaga: NIE niszczymy m_cudaContext, bo należy do głównego silnika!
}

bool OptixDenoiserWrapper::denoise(const float4* d_inputHDR, const float4* d_albedoHDR, const float4* d_normalHDR, float4* d_outputHDR, cudaStream_t stream) {
	if (!m_denoiser || !d_inputHDR || !d_outputHDR) {
		return false;
	}

	OptixImage2D inputLayer = {};
	inputLayer.data = reinterpret_cast<CUdeviceptr>(d_inputHDR);
	inputLayer.width = m_width;
	inputLayer.height = m_height;
	inputLayer.rowStrideInBytes = m_width * sizeof(float4);
	inputLayer.pixelStrideInBytes = sizeof(float4);
	inputLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;

	OptixImage2D outputLayer = {};
	outputLayer.data = reinterpret_cast<CUdeviceptr>(d_outputHDR);
	outputLayer.width = m_width;
	outputLayer.height = m_height;
	outputLayer.rowStrideInBytes = m_width * sizeof(float4);
	outputLayer.pixelStrideInBytes = sizeof(float4);
	outputLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;

	OptixDenoiserLayer layer = {};
	layer.input = inputLayer;
	layer.output = outputLayer;

	OptixDenoiserGuideLayer guideLayer = {};
	if (d_albedoHDR) {
		guideLayer.albedo.data = reinterpret_cast<CUdeviceptr>(d_albedoHDR);
		guideLayer.albedo.width = m_width;
		guideLayer.albedo.height = m_height;
		guideLayer.albedo.rowStrideInBytes = m_width * sizeof(float4);
		guideLayer.albedo.pixelStrideInBytes = sizeof(float4);
		guideLayer.albedo.format = OPTIX_PIXEL_FORMAT_FLOAT4;
	}
	if (d_normalHDR) {
		guideLayer.normal.data = reinterpret_cast<CUdeviceptr>(d_normalHDR);
		guideLayer.normal.width = m_width;
		guideLayer.normal.height = m_height;
		guideLayer.normal.rowStrideInBytes = m_width * sizeof(float4);
		guideLayer.normal.pixelStrideInBytes = sizeof(float4);
		guideLayer.normal.format = OPTIX_PIXEL_FORMAT_FLOAT4;
	}

	OptixDenoiserParams params = {};
	params.blendFactor = 0.08f; // 0.0 = 100% odszumionego obrazu

	OptixResult res = optixDenoiserInvoke(
		m_denoiser,
		stream,
		&params,
		m_d_state,
		m_stateSize,
		&guideLayer,
		&layer,
		1,
		0,
		0,
		m_d_scratch,
		m_scratchSize
	);

	if (res != OPTIX_SUCCESS) {
		std::cerr << "[Denoiser] Blad optixDenoiserInvoke: " << res << std::endl;
		return false;
	}

	return true;
}
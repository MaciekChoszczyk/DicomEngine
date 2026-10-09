#include "OptixDenoiserWrapper.h"
#include <iostream>

#include <optix_stubs.h>
#include <optix_function_table_definition.h>

static void optixLogCallback(unsigned int level, const char* tag, const char* message, void* /*cbdata*/) {
	std::cout << "[OptiX " << tag << " Lvl " << level << "]: " << message << std::endl;
}

bool OptixDenoiserWrapper::init(uint32_t width, uint32_t height) {
	m_width = width;
	m_height = height;

	if (cuInit(0) != CUDA_SUCCESS) {
		std::cerr << "Failed to initialize CUDA." << std::endl;
		return false;
	}

	CUdevice cuDevice;
	if (cuDeviceGet(&cuDevice, 0) != CUDA_SUCCESS) {
		std::cerr << "Failed to get CUDA device." << std::endl;
		return false;
	}

	if (cuCtxCreate(&m_cudaContext, nullptr, 0, cuDevice) != CUDA_SUCCESS) {
		std::cerr << "Failed to create CUDA context." << std::endl;
		return false;
	}

	cudaStreamCreate(&m_cudaStream);

	OptixResult res = optixInit();
	if (res != OPTIX_SUCCESS) {
		std::cerr << "Failed to initialize OptiX: " << res << std::endl;
		return false;
	}

	OptixDeviceContextOptions options = {};
	options.logCallbackFunction = optixLogCallback;
	options.logCallbackLevel = 3;
	if (optixDeviceContextCreate(m_cudaContext, &options, &m_optixContext) != OPTIX_SUCCESS) {
		std::cerr << "Failed to create OptiX device context." << std::endl;
		return false;
	}

	OptixDenoiserOptions denoiserOpts = {};
	denoiserOpts.guideAlbedo = 0; 
	denoiserOpts.guideNormal = 1;

	OptixDenoiserModelKind modelKind = OPTIX_DENOISER_MODEL_KIND_TEMPORAL;
	if (optixDenoiserCreate(m_optixContext, modelKind, &denoiserOpts, &m_denoiser) != OPTIX_SUCCESS) {
		std::cerr << "error optixDenoiserCreate." << std::endl;
		return false;
	}

	OptixDenoiserSizes sizes = {};
	optixDenoiserComputeMemoryResources(m_denoiser, m_width, m_height, &sizes);
	m_stateSize = sizes.stateSizeInBytes;
	m_scratchSize = sizes.withoutOverlapScratchSizeInBytes;

	cudaMalloc(reinterpret_cast<void**>(&m_d_state), m_stateSize);
	cudaMalloc(reinterpret_cast<void**>(&m_d_scratch), m_scratchSize);

	if (optixDenoiserSetup(m_denoiser, m_cudaStream, m_width, m_height,
		m_d_state, m_stateSize, m_d_scratch, m_scratchSize) != OPTIX_SUCCESS) {
		std::cerr << "error optixDenoiserSetup." << std::endl;
		return false;
	}

	cudaStreamSynchronize(m_cudaStream);

	std::cout << "[Denoiser] OptiX AI Denoiser configured "
		<< m_width << "x" << m_height
		<< " (State: " << (m_stateSize / 1024 / 1024) << " MB, Scratch: "
		<< (m_scratchSize / 1024 / 1024) << " MB)" << std::endl;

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
	if (m_cudaStream) {
		cudaStreamDestroy(m_cudaStream);
		m_cudaStream = nullptr;
	}
	if (m_cudaContext) {
		cuCtxDestroy(m_cudaContext);
		m_cudaContext = nullptr;
	}
}

bool OptixDenoiserWrapper::denoise(CUdeviceptr inputBuffer, CUdeviceptr outputBuffer, CUdeviceptr outputNormal, CUdeviceptr outputFlow, CUdeviceptr d_prevOutput, bool resetHistory) {
	if (!m_denoiser || !inputBuffer || !outputBuffer || !outputNormal || !outputFlow || !d_prevOutput) {
		return false;
	}

	OptixImage2D inputLayer = {};
	inputLayer.data = inputBuffer;
	inputLayer.width = m_width;
	inputLayer.height = m_height;
	inputLayer.rowStrideInBytes = m_width * 4 * sizeof(float); // float4 = RGBA32F
	inputLayer.pixelStrideInBytes = 4 * sizeof(float);
	inputLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;

	OptixImage2D outputLayer = {};
	outputLayer.data = outputBuffer;
	outputLayer.width = m_width;
	outputLayer.height = m_height;
	outputLayer.rowStrideInBytes = m_width * 4 * sizeof(float);
	outputLayer.pixelStrideInBytes = 4 * sizeof(float);
	outputLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;

	OptixImage2D prevOutputLayer = {};
	prevOutputLayer.data = d_prevOutput;
	prevOutputLayer.width = m_width;
	prevOutputLayer.height = m_height;
	prevOutputLayer.rowStrideInBytes = m_width * 4 * sizeof(float);
	prevOutputLayer.pixelStrideInBytes = 4 * sizeof(float);
	prevOutputLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;

	OptixDenoiserLayer layer = {};
	layer.input = inputLayer;
	layer.output = outputLayer;
	layer.previousOutput = prevOutputLayer;

	OptixDenoiserGuideLayer guideLayer = {};

	OptixImage2D normalLayer = {};
	normalLayer.data = outputNormal;
	normalLayer.width = m_width;
	normalLayer.height = m_height;
	normalLayer.rowStrideInBytes = m_width * 4 * sizeof(float);
	normalLayer.pixelStrideInBytes = 4 * sizeof(float);
	normalLayer.format = OPTIX_PIXEL_FORMAT_FLOAT4;
	guideLayer.normal = normalLayer;

	OptixImage2D flowLayer = {};
	flowLayer.data = outputFlow;
	flowLayer.width = m_width;
	flowLayer.height = m_height;
	flowLayer.rowStrideInBytes = m_width * 2 * sizeof(uint16_t);
	flowLayer.pixelStrideInBytes = 2 * sizeof(uint16_t);
	flowLayer.format = OPTIX_PIXEL_FORMAT_HALF2;
	guideLayer.flow = flowLayer;


	OptixDenoiserParams params = {};
	params.blendFactor = 0.0f; 
	params.hdrIntensity = 0;   
	params.hdrAverageColor = 0;
	params.temporalModeUsePreviousLayers = resetHistory ? 0 : 1;

	
	OptixResult res = optixDenoiserInvoke(
		m_denoiser,
		m_cudaStream,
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
		std::cerr << "error optixDenoiserInvoke: " << res << std::endl;
		return false;
	}

	return true;
}
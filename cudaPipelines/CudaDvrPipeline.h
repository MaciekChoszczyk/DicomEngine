#pragma once

#include <cudaPipelines/ICudaVolumePipeline.h>

class CudaDvrPipeline : public ICudaVolumePipeline {
public:
	CudaDvrPipeline() = default;
	~CudaDvrPipeline() override;

	void render(const CudaFrameContext& ctx) override;
	void onResize(uint32_t width, uint32_t height) override;
private:
	float* d_macroGrid = nullptr;
	int3 macroGridDim = { 0, 0, 0 };
	cudaTextureObject_t cachedVolumeTex = 0;

	float cachedSlope = 0.0f;
	float cachedIntercept = 0.0f;

	void rebuildMacroGrid(const CudaFrameContext& ctx);
};
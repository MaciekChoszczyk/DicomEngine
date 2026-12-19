#pragma once

#include <cudaPipelines/ICudaVolumePipeline.h>

class CudaDvrPipeline : public ICudaVolumePipeline {
public:
	CudaDvrPipeline() = default;
	~CudaDvrPipeline() override = default;

	void render(const CudaFrameContext& ctx) override;
	void onResize(uint32_t width, uint32_t height) override;
};
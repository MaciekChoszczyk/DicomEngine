#pragma once
#include <cudaPipelines/ICudaVolumePipeline.h>
#include <DicomLoader.h>

class CudaMipPipeline : public ICudaVolumePipeline {
public:
	CudaMipPipeline() = default;
	~CudaMipPipeline() noexcept override = default;

	void render(const CudaFrameContext& ctx) override;
	void onResize(uint32_t width, uint32_t height) override;
};
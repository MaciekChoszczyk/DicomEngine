#pragma once
#include <cudaPipelines/ICudaVolumePipeline.h>
#include <DicomLoader.h>

class CudaMipPipeline : public ICudaVolumePipeline {
public:
	explicit CudaMipPipeline(const DicomLoader::VolumeData& volume);
	~CudaMipPipeline() noexcept override;

	void render(const CudaFrameContext& ctx) override;
	void onResize(uint32_t width, uint32_t height) override;
private:
	cudaArray_t d_volumeArray = nullptr;
	cudaTextureObject_t volumeTex3D = 0;
	cudaSurfaceObject_t outputSurface = 0;
};
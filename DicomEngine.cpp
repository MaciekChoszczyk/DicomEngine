#include "DicomEngine.h"
#include <iostream>

static void computeVolumeHistogram(const DicomLoader::VolumeData& volume, std::vector<float>& outHistogram, int numBins = 1024) {
	if (volume.pixelData.size() < 2) return;

	const size_t voxelCount = volume.pixelData.size() / sizeof(uint16_t);
	const uint16_t* rawPixels = reinterpret_cast<const uint16_t*>(volume.pixelData.data());

	const float minHU = -1024.0f;
	const float maxHU = 3072.0f;
	const float range = maxHU - minHU;

	std::vector<uint32_t> counts(numBins, 0);
	const float slope = static_cast<float>(volume.rescaleSlope);
	const float intercept = static_cast<float>(volume.rescaleIntercept);
	const bool isSigned = (intercept >= -100.0f);

	for (size_t i = 0; i < voxelCount; ++i) {
		float raw = static_cast<float>(rawPixels[i]);
		if (isSigned && raw > 32767.0f) {
			raw -= 65536.0f;
		}

		float hu = raw * slope + intercept;
		if (hu < minHU || hu > maxHU) continue;

		float t = (hu - minHU) / range;
		int bin = std::clamp(static_cast<int>(t * (numBins - 1)), 0, numBins - 1);
		counts[bin]++;
	}

	int startBin = static_cast<int>(((-950.0f - minHU) / range) * numBins);
	uint32_t maxCount = 1;
	for (int i = std::max(0, startBin); i < numBins; ++i) {
		maxCount = std::max(maxCount, counts[i]);
	}

	outHistogram.resize(numBins);
	const float logMax = std::log1p(static_cast<float>(maxCount));
	for (int i = 0; i < numBins; ++i) {
		outHistogram[i] = std::clamp(std::log1p(static_cast<float>(counts[i])) / logMax, 0.0f, 1.0f);
	}
}

DicomEngine::DicomEngine()
	: vulkanWindow(2560, 1800, "DicomEngine"),
	vulkanDevice(vulkanWindow) {

	inputManager.init(vulkanWindow.getGLFWwindow());
	glfwSetInputMode(vulkanWindow.getGLFWwindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);


	vulkanSwapChain = std::make_unique<VulkanSwapChain>(vulkanDevice, vulkanWindow);
	vulkanRenderPass = std::make_unique<VulkanRenderPass>(vulkanDevice, vulkanSwapChain->getImageFormat());
	vulkanFramebuffers = std::make_unique<VulkanFramebuffers>(vulkanDevice, *vulkanSwapChain, *vulkanRenderPass);

	vulkanRenderer = std::make_unique<VulkanRenderer>(vulkanDevice, *vulkanSwapChain, vulkanWindow);

	vulkanUI = std::make_unique<VulkanUI>(vulkanDevice, *vulkanRenderPass, *vulkanSwapChain, vulkanWindow.getGLFWwindow());

	camera = std::make_unique<FlyCamera>(glm::vec3(0.0f, 0.0f, 2.5f));


	cudaResources = std::make_unique<CudaResources>();

	createDicomVolumeTextureImage();
	createDicomVolumeTextureSampler();

	createTransferFunctionTextureImage();
	createTransferFunctionTextureSampler();


	//<>
	//createDescriptorPool();

	//createComputeDescriptorSetLayout();
	//createComputeDescriptorSets();
	//<>
	// 
	// <>
	//vulkanComputePipeline = std::make_unique<VulkanComputePipeline>(
	//	vulkanDevice,
	//	"shaders/pathtrace.comp.spv",
	//	computeDescriptorSetLayout,
	//	sizeof(WindowingPushConstant)
	//);
	//<>

	volumePipelines.resize(static_cast<size_t>(RenderMode::Count));

	volumePipelines[static_cast<size_t>(RenderMode::Mip)] = std::make_unique<MipPipeline>(
		vulkanDevice, dicomImage->getImageView(), dicomTextureSampler,
		vulkanSwapChain->getExtent().width, vulkanSwapChain->getExtent().height
	);

	volumePipelines[static_cast<size_t>(RenderMode::Dvr)] = std::make_unique<DvrPipeline>(
		vulkanDevice, dicomImage->getImageView(), dicomTextureSampler, tfImage->getImageView(), tfTextureSampler,
		vulkanSwapChain->getExtent().width, vulkanSwapChain->getExtent().height
	);

	volumePipelines[static_cast<size_t>(RenderMode::PathTrace)] = std::make_unique<PathTraceRawPipeline>(
		vulkanDevice, dicomImage->getImageView(), dicomTextureSampler, tfImage->getImageView(), tfTextureSampler,
		vulkanSwapChain->getExtent().width, vulkanSwapChain->getExtent().height
	);

	uint32_t width = vulkanSwapChain->getExtent().width;
	uint32_t height = vulkanSwapChain->getExtent().height;

	cudaOutputImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		width,
		height,
		VK_FORMAT_R32G32B32A32_SFLOAT,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY,
		VK_IMAGE_ASPECT_COLOR_BIT,
		1,
		true // isExportable = true
	);

	cudaOutputImage->transitionLayout(
		VK_IMAGE_LAYOUT_UNDEFINED,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
	);

	cudaResources->bindOutputImage(cudaOutputImage->getWin32Handle(), cudaOutputImage->getAllocationSize(), width, height);
	cudaMipPipeline = std::make_unique<CudaMipPipeline>();
	cudaPathTracingPipeline = std::make_unique<CudaPathTracingPipeline>();

}

DicomEngine::~DicomEngine() noexcept {

	vkDeviceWaitIdle(vulkanDevice.getDevice());

	cudaResources.reset();
	cudaOutputImage.reset();

	//if (d_denoiserOutput) {
	//	cudaFree(reinterpret_cast<void*>(d_denoiserOutput));
	//	d_denoiserOutput = 0;
	//}
	//if (d_denoiserPrevOutput) {
	//	cudaFree(reinterpret_cast<void*>(d_denoiserPrevOutput));
	//	d_denoiserPrevOutput = 0;
	//}

	//if (cudaExtMemInput) {
	//	cudaDestroyExternalMemory(cudaExtMemInput);
	//	cudaExtMemInput = nullptr;
	//}
	//if (cudaExtMemNormal) {
	//	cudaDestroyExternalMemory(cudaExtMemNormal);
	//	cudaExtMemNormal = nullptr;
	//}
	//if (cudaExtMemFlow) {
	//	cudaDestroyExternalMemory(cudaExtMemFlow);
	//	cudaExtMemFlow = nullptr;
	//}

	if (dicomTextureSampler != VK_NULL_HANDLE) {
		vkDestroySampler(vulkanDevice.getDevice(), dicomTextureSampler, nullptr);
	}

	if (tfTextureSampler != VK_NULL_HANDLE) {
		vkDestroySampler(vulkanDevice.getDevice(), tfTextureSampler, nullptr);
	}
	
	//if (computeDescriptorSetLayout != VK_NULL_HANDLE) {
	//	vkDestroyDescriptorSetLayout(vulkanDevice.getDevice(), computeDescriptorSetLayout, nullptr);
	//	computeDescriptorSetLayout = VK_NULL_HANDLE;
	//}

	//if (descriptorPool != VK_NULL_HANDLE) {
	//	vkDestroyDescriptorPool(vulkanDevice.getDevice(), descriptorPool, nullptr);
	//}

}

void DicomEngine::run() {
	std::cout << "Engine initialized successfully!\n";

	while (!vulkanWindow.shouldClose()) {
		vulkanWindow.pollEvents();

		float currentTime = static_cast<float>(glfwGetTime());
		deltaTime = currentTime - lastFrame;
		lastFrame = currentTime;
		bool isMoving = (glfwGetMouseButton(vulkanWindow.getGLFWwindow(), GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);

		if (glfwGetMouseButton(vulkanWindow.getGLFWwindow(), GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
			camera->update(inputManager, deltaTime);
		}

		if (inputManager.isKeyPressed(GLFW_KEY_1)) {
			currentRenderMode = RenderMode::PathTrace;
			frameIndex = 0; 
		}

		if (inputManager.isKeyPressed(GLFW_KEY_2)) {
			currentRenderMode = RenderMode::Dvr;
		}

		if (inputManager.isKeyPressed(GLFW_KEY_3)) {
			currentRenderMode = RenderMode::Mip;
		}

		if (inputManager.isKeyPressed(GLFW_KEY_4)) {
			currentRenderMode = RenderMode::CudaMip;
		}

		if (inputManager.isKeyPressed(GLFW_KEY_5)) {
			currentRenderMode = RenderMode::CudaPathTrace;
			frameIndex = 0; 
		}

		VkImage sourceImageToBlit = VK_NULL_HANDLE;

		auto& activePipeline = volumePipelines[static_cast<size_t>(currentRenderMode)];

		auto commandBuffer = vulkanRenderer->beginFrame();
		if (commandBuffer != VK_NULL_HANDLE) {
			VkExtent2D extent = vulkanSwapChain->getExtent();
			float aspectRatio = static_cast<float>(extent.width) / static_cast<float>(extent.height);
			glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspectRatio, 0.002f, 100.0f);
			proj[1][1] *= -1.0f;

			glm::mat4 view = camera->getViewMatrix();

			if (view != prevViewMatrix) {
				frameIndex = 0;
				prevViewMatrix = view;
			}

			glm::mat4 viewProj = proj * view;
			glm::mat4 invViewProj = glm::inverse(viewProj);

			pushConstants.invViewProj = invViewProj;
			pushConstants.prevViewProj = prevViewProjMatrix;
			pushConstants.cameraPos = glm::vec4(camera->getPosition(), 1.0f);
			pushConstants.time = currentTime;
			pushConstants.frameIndex = frameIndex;
			pushConstants.renderMode = isMoving ? 6 : 1;

			//
			/////

			VkImage sourceImageToBlit = VK_NULL_HANDLE;

			if (currentRenderMode == RenderMode::CudaMip || currentRenderMode == RenderMode::CudaPathTrace) {
				CudaFrameContext cudaCtx{};
				cudaCtx.stream = cudaResources->getStream();
				cudaCtx.outputSurface = cudaResources->getOutputSurface();
				cudaCtx.width = extent.width;
				cudaCtx.height = extent.height;
				cudaCtx.time = currentTime;
				cudaCtx.pc = pushConstants;
				cudaCtx.volumeTex3D = cudaResources->getVolumeTexture();
				cudaCtx.tfTex1d = cudaResources->getTransferFunctionTexture();

				uint32_t anyMorph = (256u | 1024u | 2048u);
				if ((pushConstants.clipFlags & anyMorph) != 0u && (pushConstants.clipFlags & 512u) != 0u) {
					pushConstants.morphFactor = 0.5f - 0.5f * cosf(currentTime * 1.4f);
					frameIndex = 0;
					pushConstants.frameIndex = 0;
				}

				if (currentRenderMode == RenderMode::CudaMip) {
					cudaMipPipeline->render(cudaCtx);
				} else {
					cudaPathTracingPipeline->render(cudaCtx);
				}

				cudaStreamSynchronize(cudaResources->getStream());
				sourceImageToBlit = cudaOutputImage->getImage();
			} else {
				auto& activePipeline = volumePipelines[static_cast<size_t>(currentRenderMode)];
				activePipeline->recordCompute(commandBuffer, pushConstants);
				sourceImageToBlit = activePipeline->getOutputImage();
			}

			//dvrPipeline->recordCompute(commandBuffer, pushConstants);

			//// Compute pass <>
			//vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, vulkanComputePipeline->getPipeline());

			//vkCmdBindDescriptorSets(
			//	commandBuffer,
			//	VK_PIPELINE_BIND_POINT_COMPUTE,
			//	vulkanComputePipeline->getPipelineLayout(),
			//	0, 1, &computeDescriptorSet,
			//	0, nullptr
			//);

			//vkCmdPushConstants(
			//	commandBuffer,
			//	vulkanComputePipeline->getPipelineLayout(),
			//	VK_SHADER_STAGE_COMPUTE_BIT,
			//	0, sizeof(WindowingPushConstant),
			//	&pushConstants
			//);

			//uint32_t groupX = (extent.width + 15) / 16;
			//uint32_t groupY = (extent.height + 15) / 16;
			//vkCmdDispatch(commandBuffer, groupX, groupY, 1);

			////
			//vkEndCommandBuffer(commandBuffer);
			//////////////////////////////////////////////////// OPTIX
			///// TODO try to get rid of waitIdle(), (cudaSynchronize(0)) ----> switch to cudaexternalsemaphorewaitparams (async for cpu)

			//VkSubmitInfo computeSubmitInfo{};
			//computeSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
			//computeSubmitInfo.commandBufferCount = 1;
			//computeSubmitInfo.pCommandBuffers = &commandBuffer;

			//vkQueueSubmit(vulkanDevice.getGraphicsQueue(), 1, &computeSubmitInfo, VK_NULL_HANDLE);

			//
			//vkQueueWaitIdle(vulkanDevice.getGraphicsQueue());

			//size_t imageSizeBytes = extent.width * extent.height * 4 * sizeof(float);
			//bool resetHistory = (frameIndex == 0);
			//denoiser.denoise(
			//	d_denoiserInput,
			//	d_denoiserOutput,
			//	d_denoiserNormal,
			//	d_denoiserFlow,
			//	d_denoiserPrevOutput,
			//	resetHistory
			//);

			//
			//
			//cudaMemcpyAsync(
			//	reinterpret_cast<void*>(d_denoiserInput),
			//	reinterpret_cast<void*>(d_denoiserOutput),
			//	imageSizeBytes,
			//	cudaMemcpyDeviceToDevice,
			//	0
			//);

			//cudaMemcpyAsync(
			//	reinterpret_cast<void*>(d_denoiserPrevOutput),
			//	reinterpret_cast<void*>(d_denoiserOutput),
			//	imageSizeBytes,
			//	cudaMemcpyDeviceToDevice,
			//	0
			//);


			//cudaStreamSynchronize(0);
			//prevViewProjMatrix = viewProj;
			/////////////////////////////

			//VkCommandBufferBeginInfo beginInfo{};
			//beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
			//beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
			//vkBeginCommandBuffer(commandBuffer, &beginInfo);
			// <>

			VkImage currentSwapImage = vulkanSwapChain->getImages()[vulkanRenderer->getCurrentImageIndex()];

			VkImageMemoryBarrier swapchainBarrier{};
			swapchainBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			swapchainBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			swapchainBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			swapchainBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			swapchainBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			swapchainBarrier.image = currentSwapImage;
			swapchainBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			swapchainBarrier.srcAccessMask = 0;
			swapchainBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

			vkCmdPipelineBarrier(
				commandBuffer,
				VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT,
				0,
				0, nullptr,
				0, nullptr,
				1, &swapchainBarrier
			);

			VkImageBlit blitRegion{};
			blitRegion.srcOffsets[0] = { 0, 0, 0 };
			blitRegion.srcOffsets[1] = { static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1 };
			blitRegion.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

			blitRegion.dstOffsets[0] = { 0, 0, 0 };
			blitRegion.dstOffsets[1] = { static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1 };
			blitRegion.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

			vkCmdBlitImage(
				commandBuffer,
				sourceImageToBlit, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				//dvrPipeline->getOutputImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				currentSwapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				1, &blitRegion,
				VK_FILTER_LINEAR
			);

			swapchainBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			swapchainBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
			swapchainBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			swapchainBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

			vkCmdPipelineBarrier(
				commandBuffer,
				VK_PIPELINE_STAGE_TRANSFER_BIT,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				0,
				0, nullptr,
				0, nullptr,
				1, &swapchainBarrier
			);

			vulkanRenderer->beginSwapChainRenderPass(commandBuffer, *vulkanRenderPass, *vulkanFramebuffers);

			frameIndex++;

			if (vulkanUI) {

				UIState state{};
				state.sampleCount = frameIndex;
				state.currentFPS = ImGui::GetIO().Framerate;
				state.pushConstants = this->pushConstants;
				state.huHistogram = this->volumeHistogram;

				vulkanUI->beginFrame();
				vulkanUI->renderUI(state, tfPoints);
				vulkanUI->endFrame(commandBuffer);

				if (state.windowingChanged) {
					this->pushConstants = state.pushConstants;
					frameIndex = 0;
				}

				if (state.tfChanged) {
					frameIndex = 0;
					updateTransferFunctionTexture(tfPoints);
				}
			}

			vulkanRenderer->endSwapChainRenderPass(commandBuffer);

			vulkanRenderer->endFrame();
		}

		inputManager.update();
	}

	vkDeviceWaitIdle(vulkanDevice.getDevice());
	std::cout << "Window closed, closing engine \n";
}

/*
void DicomEngine::createVertexBuffers() {
	VkDeviceSize bufferSize = sizeof(quadVertices[0]) * quadVertices.size();

	vertexBuffer = std::make_unique<VulkanBuffer>(vulkanDevice, bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU);

	vertexBuffer->writeToBuffer(quadVertices.data(), bufferSize);
}

void DicomEngine::createIndexBuffers() {
	VkDeviceSize bufferSize = sizeof(quadIndices[0]) * quadIndices.size();

	indexBuffer = std::make_unique<VulkanBuffer>(
		vulkanDevice,
		bufferSize,
		VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU
	);

	indexBuffer->writeToBuffer(quadIndices.data(), bufferSize);
}


*/

void DicomEngine::createDicomVolumeTextureImage() {
	DicomLoader::VolumeData volume;

	//D:\Dicom\spine_mets_ct_seg\13697\59962\35784
	// 
	//D:/Dicom/spine_mets_ct_seg/13697/59962/35784
	// 
	//D:\Dicom\acrin_nsclc_fdg_pet\ACRIN-NSCLC-FDG-PET-188\79674\30498

	//D:/Dicom/spine_mets_ct_seg/13697/59962/35784
	// D:/Dicom/acrin_nsclc_fdg_pet/ACRIN-NSCLC-FDG-PET-188/79674/30498
	// 
	// 
	//D:/Dicom/eay131/EAY131-2921887/78798/72154
	//D:/Dicom/cptac_luad/C3N-02948/94020/78715
	//D:/Dicom/varepop_apollo/AP-26JK/94774/82144
	//D:/Dicom/anti_pd_1_lung/PD-1-Lung-00020/02707/53014
	//D:/Dicom/cc_tumor_heterogeneity/CCTH-B08/97023/84193
	//D:/Dicom/covid_19_ny_sbu/A729169/1900-12-31-CT CHEST PULMONARY ANGIO WITH IV CON-34628/8-CTA 0.5 CE-30001
	//D:\Dicom\varepop_apollo\AP-26JK\94774\82144
	// 
	//D:/Dicom/varepop_apollo/AP-V7RJ/1976-11-20-CT THORAX WO CONT-54647/8-ST   Vol. 0.5-98091

	//D:/Dicom/nsclc_radiogenomics/AMC-015/69413/68007

	//NIFT
	//"D:/Dicom/drive-download-20261128T132009Z-1-001/0c7100e48b20.nii/0c7100e48b20.nii"
	//"D:/Dicom/drive-download-20261128T132009Z-1-001/5bdf4834dadb.nii/5bdf4834dadb.nii"
	//"D:/Dicom/drive-download-20261128T132009Z-1-001/3201d045d775.nii/3201d045d775.nii"

	//"D:/Dicom/drive-download-20261128T131926Z-1-001/6a8ffc45e8e9.nii/6a8ffc45e8e9.nii"
	//"D:/Dicom/drive-download-20261128T131926Z-1-001/05343e7a6fa1.nii/05343e7a6fa1.nii"
	//"D:/Dicom/drive-download-20261128T131926Z-1-001/afdd9a8e13f1.nii/afdd9a8e13f1.nii"

	//if (!DicomLoader::LoadNiftiFile("D:/Dicom/drive-download-20261128T132009Z-1-001/5bdf4834dadb.nii/5bdf4834dadb.nii", volume)) {
	//	throw std::runtime_error("Failed to load NIfTI file!");
	//}

	//D:/Dicom/soft_tissue_sarcoma/STS_019/2001-11-27-PET CT with registered MR-87913/2-CT IMAGES - ARMS - RESEARCH-13068
	//D:/Dicom/cptac_stad/C3L-06423/2012-04-06-42581/7-Body 1.0 CE  1.0 abdomen CE-25512
	//D:/Dicom/20261201_130031_001/CT
	if (!DicomLoader::LoadDirectory("D:/Dicom/cptac_stad/C3L-06423/2012-04-06-42581/7-Body 1.0 CE  1.0 abdomen CE-25512", volume)) {
		throw std::runtime_error("Failed to load DICOM file!");
	}

	//D:/Dicom/_28.128um_UCL-ZCR-2629_heart_complete-organ_pag-0.11_0.09_jp2_
	// D:/Dicom/_16.936um_LADAF-2024-38_eye-left_complete-organ_jp2_
	// D:/Dicom/_38.38um_A109_lung_complete-organ_pag-0.06_0.14_jp2_
    // D:/Dicom/_76.76um_A109_lung_complete-organ_pag-0.06_0.14_jp2_


	//if (!DicomLoader::LoadJp2Directory("D:/Dicom/_28.128um_UCL-ZCR-2629_heart_complete-organ_pag-0.11_0.09_jp2_", volume, 0.028128)) {
	//	throw std::runtime_error("Failed to load JP2 volume!");
	//}

	computeVolumeHistogram(volume, this->volumeHistogram);

	VkDeviceSize imageSize = volume.pixelData.size();

	pushConstants.windowCenter = -600.0f;
	pushConstants.windowWidth = 1500.0f;
	pushConstants.rescaleSlope = volume.rescaleSlope;
	pushConstants.rescaleIntercept = volume.rescaleIntercept;

	float sizeX = volume.width * static_cast<float>(volume.spacingX);
	float sizeY = volume.height * static_cast<float>(volume.spacingY);
	float sizeZ = volume.depth * static_cast<float>(volume.spacingZ);

	float maxSize = std::max({ sizeX, sizeY, sizeZ });

	sizeX = sizeX / maxSize;
	sizeY = sizeY / maxSize;
	sizeZ = sizeZ / maxSize;

	pushConstants.volumeScale = glm::vec4(sizeX, sizeY, sizeZ, 1.0f);

	std::cout << "DICOM Info:"
		<< " Slope: " << volume.rescaleSlope
		<< " Intercept: " << volume.rescaleIntercept << "\n";

	//const uint16_t* p16 = reinterpret_cast<const uint16_t*>(volume.pixelData.data());
	//std::cout << "Sample raw pixels: "
	//	<< p16[0] << ", " << p16[256 * 512 + 256] << "\n";

	VulkanBuffer stagingBuffer(
		vulkanDevice,
		imageSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU
	);

	stagingBuffer.writeToBuffer(volume.pixelData.data(), imageSize);

	dicomImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		volume.width,
		volume.height,
		VK_FORMAT_R16_UNORM,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY,
		VK_IMAGE_ASPECT_COLOR_BIT,
		volume.depth
	);

	dicomImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	dicomImage->copyFromBuffer(stagingBuffer.getBuffer());
	dicomImage->transitionLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

	if (cudaResources) {
		cudaResources->uploadVolume3D(volume.pixelData.data(), volume.width, volume.height, volume.depth);
	}

	//auto extent = vulkanSwapChain->getExtent();
	/// optix need tiling linear but crashes cache hit todo find solution

	//<>

	//computeOutputImage = std::make_unique<VulkanImage>(
	//	vulkanDevice,
	//	extent.width,
	//	extent.height,
	//	VK_FORMAT_R32G32B32A32_SFLOAT,
	//	VK_IMAGE_TILING_LINEAR,
	//	VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
	//	VMA_MEMORY_USAGE_GPU_ONLY,
	//	VK_IMAGE_ASPECT_COLOR_BIT,
	//	1,
	//	true // isExportable
	//);

	//computeOutputImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

	//normalImage = std::make_unique<VulkanImage>(
	//	vulkanDevice,
	//	extent.width,
	//	extent.height,
	//	VK_FORMAT_R32G32B32A32_SFLOAT,
	//	VK_IMAGE_TILING_LINEAR,
	//	VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
	//	VMA_MEMORY_USAGE_GPU_ONLY,
	//	VK_IMAGE_ASPECT_COLOR_BIT,
	//	1,
	//	true // isExportable
	//);

	//normalImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

	//////



	//accumulationImage = std::make_unique<VulkanImage>(
	//	vulkanDevice,
	//	extent.width,
	//	extent.height,
	//	VK_FORMAT_R32G32B32A32_SFLOAT,
	//	VK_IMAGE_TILING_OPTIMAL,
	//	VK_IMAGE_USAGE_STORAGE_BIT,
	//	VMA_MEMORY_USAGE_GPU_ONLY,
	//	VK_IMAGE_ASPECT_COLOR_BIT,
	//	1
	//);

	//accumulationImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

	///////

	//flowImage = std::make_unique<VulkanImage>(
	//	vulkanDevice,
	//	extent.width,
	//	extent.height,
	//	VK_FORMAT_R16G16_SFLOAT,
	//	VK_IMAGE_TILING_LINEAR,
	//	VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
	//	VMA_MEMORY_USAGE_GPU_ONLY,
	//	VK_IMAGE_ASPECT_COLOR_BIT,
	//	1,
	//	true // isExportable
	//);

	//flowImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

	///// optix initialization

	//denoiser.init(extent.width, extent.height);
	//size_t imageSizeBytes = extent.width * extent.height * 4 * sizeof(float);
	//size_t flowSizeBytes = extent.width * extent.height * 2 * sizeof(uint16_t);

	///// output image compute
	//cudaExternalMemoryHandleDesc memDesc{};
	//memDesc.type = cudaExternalMemoryHandleTypeOpaqueWin32;
	//memDesc.handle.win32.handle = computeOutputImage->getWin32Handle();
	//memDesc.size = imageSizeBytes;

	//cudaImportExternalMemory(&cudaExtMemInput, &memDesc);
	/////

	//cudaExternalMemoryBufferDesc bufferDesc{};
	//bufferDesc.offset = 0;
	//bufferDesc.size = imageSizeBytes;
	//bufferDesc.flags = 0;

	//void* devPtr = nullptr;
	//cudaExternalMemoryGetMappedBuffer(&devPtr, cudaExtMemInput, &bufferDesc);
	//d_denoiserInput = reinterpret_cast<CUdeviceptr>(devPtr);

	//cudaMalloc(reinterpret_cast<void**>(&d_denoiserOutput), imageSizeBytes);
	//// //
	//cudaExternalMemoryHandleDesc normalMemDesc{};
	//normalMemDesc.type = cudaExternalMemoryHandleTypeOpaqueWin32;
	//normalMemDesc.handle.win32.handle = normalImage->getWin32Handle();
	//normalMemDesc.size = imageSizeBytes;

	//cudaImportExternalMemory(&cudaExtMemNormal, &normalMemDesc);

	//cudaExternalMemoryBufferDesc normalBufferDesc{};
	//normalBufferDesc.offset = 0;
	//normalBufferDesc.size = imageSizeBytes;
	//normalBufferDesc.flags = 0;

	//void* devPtrNormal = nullptr;
	//cudaExternalMemoryGetMappedBuffer(&devPtrNormal, cudaExtMemNormal, &normalBufferDesc);
	//d_denoiserNormal = reinterpret_cast<CUdeviceptr>(devPtrNormal);

	///// flow image
	//cudaExternalMemoryHandleDesc flowMemDesc{};
	//flowMemDesc.type = cudaExternalMemoryHandleTypeOpaqueWin32;
	//flowMemDesc.handle.win32.handle = flowImage->getWin32Handle();
	//flowMemDesc.size = flowSizeBytes;
	//cudaImportExternalMemory(&cudaExtMemFlow, &flowMemDesc);

	//cudaExternalMemoryBufferDesc flowBufferDesc{};
	//flowBufferDesc.offset = 0;
	//flowBufferDesc.size = flowSizeBytes;
	//flowBufferDesc.flags = 0;
	//void* devPtrFlow = nullptr;
	//cudaExternalMemoryGetMappedBuffer(&devPtrFlow, cudaExtMemFlow, &flowBufferDesc);
	//d_denoiserFlow = reinterpret_cast<CUdeviceptr>(devPtrFlow);


	//cudaMalloc(reinterpret_cast<void**>(&d_denoiserPrevOutput), imageSizeBytes);
	//cudaMemset(reinterpret_cast<void*>(d_denoiserPrevOutput), 0, imageSizeBytes);

	// <>
}

void DicomEngine::createDicomVolumeTextureSampler() {
	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = VK_FILTER_LINEAR;
	samplerInfo.minFilter = VK_FILTER_LINEAR;
	samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.anisotropyEnable = VK_FALSE;
	samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
	samplerInfo.unnormalizedCoordinates = VK_FALSE;
	samplerInfo.compareEnable = VK_FALSE;
	samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;

	if (vkCreateSampler(vulkanDevice.getDevice(), &samplerInfo, nullptr, &dicomTextureSampler) != VK_SUCCESS) {
		throw std::runtime_error("failed to create texture sampler!");
	}
}

void DicomEngine::createTransferFunctionTextureImage() {
	const uint32_t tfWidth = 256;
	const uint32_t tfHeight = 1;
	VkDeviceSize imageSize = tfWidth * tfHeight * 4; // 1024 bytes  

	stagingBufferTF = std::make_unique<VulkanBuffer>(
		vulkanDevice,
		imageSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VMA_MEMORY_USAGE_CPU_TO_GPU
	);

	tfImage = std::make_unique<VulkanImage>(
		vulkanDevice,
		tfWidth,
		tfHeight,
		VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_TILING_OPTIMAL,
		VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY,
		VK_IMAGE_ASPECT_COLOR_BIT
	);
	
	updateTransferFunctionTexture(this->tfPoints);

}

std::vector<uint8_t> DicomEngine::generateTransferFunctionDataFromPoints(const std::vector<TFControlPoint>& tfPoints) {
	const uint32_t tfWidth = 256;
	std::vector<uint8_t> data(tfWidth * 4);

	if (tfPoints.empty()) {
		std::fill(data.begin(), data.end(), 0);
		return data;
	}

	for (uint32_t i = 0; i < tfWidth; i++) {
		float x = static_cast<float>(i) / static_cast<float>(tfWidth - 1);
		glm::vec3 color(0.0f);
		float alpha = 0.0f;
		if (x <= tfPoints.front().x) {
			color = tfPoints.front().color;
			alpha = tfPoints.front().y;
		} else if (x >= tfPoints.back().x) {
			color = tfPoints.back().color;
			alpha = tfPoints.back().y;
		} else {
			for (size_t p = 0; p + 1 < tfPoints.size(); p++) {
				if (x >= tfPoints[p].x && x <= tfPoints[p + 1].x) {
					float segmentWidth = tfPoints[p + 1].x - tfPoints[p].x;
					float t = (segmentWidth > 0.00001f) ? ((x - tfPoints[p].x) / segmentWidth) : 0.0f;

					color = glm::mix(tfPoints[p].color, tfPoints[p + 1].color, t);
					alpha = glm::mix(tfPoints[p].y, tfPoints[p + 1].y, t);
					break;
				}
			}
		}
		data[i * 4 + 0] = static_cast<uint8_t>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 1] = static_cast<uint8_t>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 2] = static_cast<uint8_t>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f);
		data[i * 4 + 3] = static_cast<uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
	}
	return data;
}

void DicomEngine::updateTransferFunctionTexture(const std::vector<TFControlPoint>& tfPoints) {
	if (!stagingBufferTF || !tfImage) return;
	std::vector<uint8_t> tfData = generateTransferFunctionDataFromPoints(tfPoints);

	stagingBufferTF->writeToBuffer(tfData.data(), tfData.size());

	tfImage->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	tfImage->copyFromBuffer(stagingBufferTF->getBuffer());
	tfImage->transitionLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

	if (cudaResources) {
		const uint32_t tfWidth = static_cast<uint32_t>(tfData.size() / 4);
		std::vector<float4> tfFloatData(tfWidth);
		for (uint32_t i = 0; i < tfWidth; ++i) {
			tfFloatData[i] = make_float4(
				tfData[i * 4 + 0] / 255.0f,
				tfData[i * 4 + 1] / 255.0f,
				tfData[i * 4 + 2] / 255.0f,
				tfData[i * 4 + 3] / 255.0f
			);
		}
		cudaResources->uploadTransferFunction1D(tfFloatData.data(), tfWidth);
	}
}

void DicomEngine::createTransferFunctionTextureSampler() {
	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = VK_FILTER_LINEAR;
	samplerInfo.minFilter = VK_FILTER_LINEAR;
	samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	samplerInfo.anisotropyEnable = VK_FALSE;
	samplerInfo.maxAnisotropy = 1.0f;
	samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	samplerInfo.unnormalizedCoordinates = VK_FALSE;

	if (vkCreateSampler(vulkanDevice.getDevice(), &samplerInfo, nullptr, &tfTextureSampler) != VK_SUCCESS) {
		throw std::runtime_error("failed to create transfer function texture sampler!");
	}
}

/*

void DicomEngine::createDescriptorPool() {
	std::array<VkDescriptorPoolSize, 2> poolSizes{}; 

	poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	poolSizes[0].descriptorCount = 10; // more than need but no headache

	poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	poolSizes[1].descriptorCount = 10;
	poolSizes[1].descriptorCount = 10;

	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
	poolInfo.pPoolSizes = poolSizes.data();
	poolInfo.maxSets = 10;

	if (vkCreateDescriptorPool(vulkanDevice.getDevice(), &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
		throw std::runtime_error("failed to create descriptor pool!");
	}
}

*/

/*
void DicomEngine::createDescriptorSets() {
	VkDescriptorSetLayout layout = vulkanPipeline->getDescriptorSetLayout();

	VkDescriptorSetAllocateInfo allocInfo{};
	allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocInfo.descriptorPool = descriptorPool;
	allocInfo.descriptorSetCount = 1;
	allocInfo.pSetLayouts = &layout;

	if (vkAllocateDescriptorSets(vulkanDevice.getDevice(), &allocInfo, &descriptorSet) != VK_SUCCESS) {
		throw std::runtime_error("failed to allocate descriptor set!");
	}

	VkDescriptorImageInfo imageInfo{};
	imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	imageInfo.imageView = dicomImage->getImageView();
	imageInfo.sampler = textureSampler;

	VkWriteDescriptorSet descriptorWrite{};
	descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrite.dstSet = descriptorSet;
	descriptorWrite.dstBinding = 0;
	descriptorWrite.dstArrayElement = 0;
	descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorWrite.descriptorCount = 1;
	descriptorWrite.pImageInfo = &imageInfo;

	vkUpdateDescriptorSets(vulkanDevice.getDevice(), 1, &descriptorWrite, 0, nullptr);
}
*/

void DicomEngine::createComputeDescriptorSetLayout() {

	VkDescriptorSetLayoutBinding storageImageBinding{};
	storageImageBinding.binding = 0;
	storageImageBinding.descriptorCount = 1;
	storageImageBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	storageImageBinding.pImmutableSamplers = nullptr;
	storageImageBinding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	VkDescriptorSetLayoutBinding volumeSamplerBinding{};
	volumeSamplerBinding.binding = 1;
	volumeSamplerBinding.descriptorCount = 1;
	volumeSamplerBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	volumeSamplerBinding.pImmutableSamplers = nullptr;
	volumeSamplerBinding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	std::array<VkDescriptorSetLayoutBinding, 5> bindings{};

	bindings[0].binding = 0;
	bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[0].descriptorCount = 1;
	bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	bindings[1].binding = 1;
	bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	bindings[1].descriptorCount = 1;
	bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	bindings[2].binding = 2;
	bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[2].descriptorCount = 1;
	bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	bindings[3].binding = 3;
	bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[3].descriptorCount = 1;
	bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	bindings[4].binding = 4;
	bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	bindings[4].descriptorCount = 1;
	bindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

	VkDescriptorSetLayoutCreateInfo layoutInfo{};
	layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
	layoutInfo.pBindings = bindings.data();

	if (vkCreateDescriptorSetLayout(vulkanDevice.getDevice(), &layoutInfo, nullptr, &computeDescriptorSetLayout) != VK_SUCCESS) {
		throw std::runtime_error("failed to create compute descriptor set layout!");
	}


}

/*

void DicomEngine::createComputeDescriptorSets() {
	VkDescriptorSetAllocateInfo allocInfo{};
	allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocInfo.descriptorPool = descriptorPool;
	allocInfo.descriptorSetCount = 1;
	allocInfo.pSetLayouts = &computeDescriptorSetLayout;

	if (vkAllocateDescriptorSets(vulkanDevice.getDevice(), &allocInfo, &computeDescriptorSet) != VK_SUCCESS) {
		throw std::runtime_error("failed to allocate compute descriptor set!");
	}


	VkDescriptorImageInfo storageImageInfo{};
	storageImageInfo.imageView = computeOutputImage->getImageView();
	storageImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;


	VkDescriptorImageInfo volumeInfo{};
	volumeInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	volumeInfo.imageView = dicomImage->getImageView();
	volumeInfo.sampler = textureSampler;

	VkDescriptorImageInfo accumImageInfo{};
	accumImageInfo.imageView = accumulationImage->getImageView();
	accumImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	VkDescriptorImageInfo normalImageInfo{};
	normalImageInfo.imageView = normalImage->getImageView();
	normalImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	VkDescriptorImageInfo flowImageInfo{};
	flowImageInfo.imageView = flowImage->getImageView();
	flowImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

	std::array<VkWriteDescriptorSet, 5> descriptorWrites{};


	descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[0].dstSet = computeDescriptorSet;
	descriptorWrites[0].dstBinding = 0;
	descriptorWrites[0].dstArrayElement = 0;
	descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[0].descriptorCount = 1;
	descriptorWrites[0].pImageInfo = &storageImageInfo;


	descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[1].dstSet = computeDescriptorSet;
	descriptorWrites[1].dstBinding = 1;
	descriptorWrites[1].dstArrayElement = 0;
	descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	descriptorWrites[1].descriptorCount = 1;
	descriptorWrites[1].pImageInfo = &volumeInfo;

	descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[2].dstSet = computeDescriptorSet;
	descriptorWrites[2].dstBinding = 2;
	descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[2].descriptorCount = 1;
	descriptorWrites[2].pImageInfo = &accumImageInfo;

	descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[3].dstSet = computeDescriptorSet;
	descriptorWrites[3].dstBinding = 3;
	descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[3].descriptorCount = 1;
	descriptorWrites[3].pImageInfo = &normalImageInfo;

	descriptorWrites[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	descriptorWrites[4].dstSet = computeDescriptorSet;
	descriptorWrites[4].dstBinding = 4;
	descriptorWrites[4].dstArrayElement = 0;
	descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	descriptorWrites[4].descriptorCount = 1;
	descriptorWrites[4].pImageInfo = &flowImageInfo;


	vkUpdateDescriptorSets(
		vulkanDevice.getDevice(),
		static_cast<uint32_t>(descriptorWrites.size()),
		descriptorWrites.data(),
		0,
		nullptr
	);
}

*/
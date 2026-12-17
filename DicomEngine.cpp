#include "DicomEngine.h"

#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
#include <algorithm>
#include <cmath>
#include <filesystem>

void DicomEngine::startAsyncVolumeLoad(const std::filesystem::path& path) {
	if (pendingVolumeLoad.valid()) {
		return; 
	}
	pendingVolumeLoad = std::async(std::launch::async, [path]() {
		return VolumeScene::prepareFromPath(path);
		});
}

void DicomEngine::finalizeVolumeLoad(const std::optional<VolumeScene::PreparedData>& prepared) {
	vkDeviceWaitIdle(vulkanDevice.getDevice());

	activeVolume.reset();
	if (prepared.has_value()) {
		activeVolume = VolumeScene::fromPreparedData(vulkanDevice, cudaResources.get(), *prepared);
	} else {
		activeVolume = VolumeScene::createEmpty(vulkanDevice, cudaResources.get());
	}

	pushConstants.windowCenter = -600.0f;
	pushConstants.windowWidth = 1500.0f;
	pushConstants.rescaleSlope = activeVolume->getRescaleSlope();
	pushConstants.rescaleIntercept = activeVolume->getRescaleIntercept();
	pushConstants.volumeScale = activeVolume->getVolumeScale();
	frameIndex = 0;

	for (auto& pipeline : volumePipelines) {
		if (pipeline) {
			pipeline->updateVolumeDescriptors(activeVolume->getImageView(), activeVolume->getSampler());
		}
	}
}

bool DicomEngine::loadVolume(const std::filesystem::path& path) {
	auto prepared = VolumeScene::prepareFromPath(path);
	finalizeVolumeLoad(prepared);
	return prepared.has_value();
}

static OpenXRContext* TryInitOpenXR(OpenXRContext& ctx) {
	if (ctx.Initialize("DicomEngineVR")) {
		return &ctx;
	}
	return nullptr;
}

DicomEngine::DicomEngine(const std::optional<std::filesystem::path>& initialVolumePath)
	: vulkanWindow(2560, 1800, "DicomEngine"),
	vulkanDevice(vulkanWindow, TryInitOpenXR(xrContext)) {

	if (xrContext.IsActive()) {
		if (xrContext.CreateSession(
			vulkanDevice.getInstance(),
			vulkanDevice.getPhysicalDevice(),
			vulkanDevice.getDevice(),
			vulkanDevice.getQueueFamilies().graphicsFamily.value())) {
			xrContext.CreateSwapchains();
		}
	}

	inputManager.init(vulkanWindow.getGLFWwindow());
	glfwSetInputMode(vulkanWindow.getGLFWwindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);


	vulkanSwapChain = std::make_unique<VulkanSwapChain>(vulkanDevice, vulkanWindow);
	vulkanRenderPass = std::make_unique<VulkanRenderPass>(vulkanDevice, vulkanSwapChain->getImageFormat());
	vulkanFramebuffers = std::make_unique<VulkanFramebuffers>(vulkanDevice, *vulkanSwapChain, *vulkanRenderPass);
	vulkanRenderer = std::make_unique<VulkanRenderer>(vulkanDevice, *vulkanSwapChain, vulkanWindow);
	vulkanUI = std::make_unique<VulkanUI>(vulkanDevice, *vulkanRenderPass, *vulkanSwapChain, vulkanWindow.getGLFWwindow());

	camera = std::make_unique<FlyCamera>(glm::vec3(0.0f, 0.0f, 2.5f));
	cudaResources = std::make_unique<CudaResources>();

	transferFunction = std::make_unique<TransferFunction>(vulkanDevice, cudaResources.get());

	if (initialVolumePath.has_value() && !initialVolumePath->empty()) {
		if (!loadVolume(*initialVolumePath)) {
			throw std::runtime_error("Failed to load initial volume: " + initialVolumePath->string());
		}
	} else {
		activeVolume = VolumeScene::createEmpty(vulkanDevice, cudaResources.get());
		pushConstants.windowCenter = -600.0f;
		pushConstants.windowWidth = 1500.0f;
		pushConstants.rescaleSlope = activeVolume->getRescaleSlope();
		pushConstants.rescaleIntercept = activeVolume->getRescaleIntercept();
		pushConstants.volumeScale = activeVolume->getVolumeScale();
	}

	initVulkanPipelines();
	initCudaInterop();

}

DicomEngine::~DicomEngine() noexcept {

	if (pendingVolumeLoad.valid()) {
		pendingVolumeLoad.wait();
	}

	vkDeviceWaitIdle(vulkanDevice.getDevice());

	if (xrContext.IsActive()) {
		xrContext.Shutdown(); 
	}

	cudaResources.reset();
	cudaOutputImage.reset();

	transferFunction.reset();
	activeVolume.reset();
}

void DicomEngine::run() {
	std::cout << "Engine initialized successfully!\n";

	while (!vulkanWindow.shouldClose()) {
		vulkanWindow.pollEvents();

		if (xrContext.IsActive()) {
			xrContext.PollEvents();
		}

		bool uiCapturesMouse = vulkanUI && ImGui::GetIO().WantCaptureMouse;
		FrameState frame = inputHandler.update(inputManager, *camera, uiCapturesMouse);

		if (frame.requestedRenderMode && currentRenderMode != *frame.requestedRenderMode) {
			currentRenderMode = *frame.requestedRenderMode;
			if (frame.resetAccumulation) {
				frameIndex = 0;
			}
		}

		if (pendingVolumeLoad.valid() &&
			pendingVolumeLoad.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
			finalizeVolumeLoad(pendingVolumeLoad.get());
		}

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
			pushConstants.cameraPos = glm::vec4(camera->getPosition(), 1.0f);
			pushConstants.time = frame.time;
			pushConstants.frameIndex = frameIndex;
			pushConstants.renderMode = frame.isCameraMoving ? 6 : 1;

			
			VkImage sourceImageToBlit = VK_NULL_HANDLE;

			if (currentRenderMode == RenderMode::CudaMip || currentRenderMode == RenderMode::CudaPathTrace) {
				CudaFrameContext cudaCtx{};
				cudaCtx.stream = cudaResources->getStream();
				cudaCtx.outputSurface = cudaResources->getOutputSurface();
				cudaCtx.width = extent.width;
				cudaCtx.height = extent.height;
				cudaCtx.time = frame.time;
				cudaCtx.pc = pushConstants;
				cudaCtx.volumeTex3D = cudaResources->getVolumeTexture();
				cudaCtx.tfTex1d = cudaResources->getTransferFunctionTexture();

				uint32_t anyMorph = (256u | 1024u | 2048u);
				if ((pushConstants.clipFlags & anyMorph) != 0u && (pushConstants.clipFlags & 512u) != 0u) {
					pushConstants.morphFactor = 0.5f - 0.5f * cosf(frame.time * 1.4f);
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


			
			vulkanRenderer->blitToSwapChain(commandBuffer, sourceImageToBlit);
			vulkanRenderer->beginSwapChainRenderPass(commandBuffer, *vulkanRenderPass, *vulkanFramebuffers);

			frameIndex++;

			if (vulkanUI) {

				UIState state{};
				state.sampleCount = frameIndex;
				state.currentFPS = ImGui::GetIO().Framerate;
				state.pushConstants = this->pushConstants;
				state.huHistogram = activeVolume->getHistogram();
				state.isLoadingVolume = pendingVolumeLoad.valid();

				vulkanUI->beginFrame();
				vulkanUI->renderUI(state, transferFunction->getPoints());
				vulkanUI->endFrame(commandBuffer);

				if (state.requestedVolumePath.has_value()) {
					startAsyncVolumeLoad(*state.requestedVolumePath);
				}

				if (state.windowingChanged) {
					this->pushConstants = state.pushConstants;
					frameIndex = 0;
				}

				if (state.tfChanged) {
					frameIndex = 0;
					transferFunction->update();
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

void DicomEngine::initVulkanPipelines() {
	uint32_t width = vulkanSwapChain->getExtent().width;
	uint32_t height = vulkanSwapChain->getExtent().height;

	volumePipelines.resize(static_cast<size_t>(RenderMode::Count));

	volumePipelines[static_cast<size_t>(RenderMode::Mip)] = std::make_unique<MipPipeline>(
		vulkanDevice, activeVolume->getImageView(), activeVolume->getSampler(),
		width, height
	);

	volumePipelines[static_cast<size_t>(RenderMode::Dvr)] = std::make_unique<DvrPipeline>(
		vulkanDevice, activeVolume->getImageView(), activeVolume->getSampler(), transferFunction->getImageView(), transferFunction->getSampler(),
		width, height
	);

	volumePipelines[static_cast<size_t>(RenderMode::PathTrace)] = std::make_unique<PathTraceRawPipeline>(
		vulkanDevice, activeVolume->getImageView(), activeVolume->getSampler(), transferFunction->getImageView(), transferFunction->getSampler(),
		width, height
	);

}

void DicomEngine::initCudaInterop() {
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

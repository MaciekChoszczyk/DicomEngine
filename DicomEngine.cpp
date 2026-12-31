#include "DicomEngine.h"
#include "openxr/OpenXRMath.h"

#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
#include <algorithm>
#include <cmath>
#include <filesystem>

static void blitImageToXrSwapchain(
	VkCommandBuffer commandBuffer,
	VkImage srcImage,
	VkExtent2D srcExtent,
	VkImage dstImage,
	VkExtent2D dstExtent)
{
	VkImageMemoryBarrier barrier{};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = dstImage;
	barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	barrier.srcAccessMask = 0;
	barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &barrier);

	VkImageBlit blit{};
	blit.srcOffsets[0] = { 0, 0, 0 };
	blit.srcOffsets[1] = { static_cast<int32_t>(srcExtent.width), static_cast<int32_t>(srcExtent.height), 1 };
	blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

	blit.dstOffsets[0] = { 0, 0, 0 };
	blit.dstOffsets[1] = { static_cast<int32_t>(dstExtent.width), static_cast<int32_t>(dstExtent.height), 1 };
	blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

	vkCmdBlitImage(
		commandBuffer,
		srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		dstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		1, &blit,
		VK_FILTER_LINEAR);

	barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		0, 0, nullptr, 0, nullptr, 1, &barrier);
}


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

	pushConstants.windowCenter = -1000.0f;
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

static OpenXRContext* TryInitOpenXR(OpenXRContext& ctx, bool enableVR) {
	if (enableVR && ctx.Initialize("DicomEngineVR")) {
		return &ctx;
	}
	return nullptr;
}

DicomEngine::DicomEngine(const std::optional<std::filesystem::path>& initialVolumePath, bool enableVR)
	: vulkanWindow(2352, 1320, "DicomEngine"),
	vulkanDevice(vulkanWindow, TryInitOpenXR(xrContext, enableVR)) {

	if (xrContext.IsActive()) {
		if (xrContext.CreateSession(
			vulkanDevice.getInstance(),
			vulkanDevice.getPhysicalDevice(),
			vulkanDevice.getDevice(),
			vulkanDevice.getQueueFamilies().graphicsFamily.value())) {
			xrContext.CreateSwapchains();
			xrInput.Initialize(xrContext.GetInstance(), xrContext.GetSession(), xrContext.GetReferenceSpace());
		}

	}

	glfwInput.init(vulkanWindow.getGLFWwindow());
	glfwSetInputMode(vulkanWindow.getGLFWwindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);


	vulkanSwapChain = std::make_unique<VulkanSwapChain>(vulkanDevice, vulkanWindow);
	vulkanRenderPass = std::make_unique<VulkanRenderPass>(vulkanDevice, vulkanSwapChain->getImageFormat());
	vulkanFramebuffers = std::make_unique<VulkanFramebuffers>(vulkanDevice, *vulkanSwapChain, *vulkanRenderPass);
	vulkanRenderer = std::make_unique<VulkanRenderer>(vulkanDevice, *vulkanSwapChain, vulkanWindow);
	vulkanUI = std::make_unique<VulkanUI>(vulkanDevice, *vulkanRenderPass, *vulkanSwapChain, vulkanWindow.getGLFWwindow());

	camera = std::make_unique<FlyCamera>(glm::vec3(0.0f, 0.0f, 1.0f));
	cudaResources = std::make_unique<CudaResources>();

	transferFunction = std::make_unique<TransferFunction>(vulkanDevice, cudaResources.get());

	if (initialVolumePath.has_value() && !initialVolumePath->empty()) {
		if (!loadVolume(*initialVolumePath)) {
			throw std::runtime_error("Failed to load initial volume: " + initialVolumePath->string());
		}
	} else {
		activeVolume = VolumeScene::createEmpty(vulkanDevice, cudaResources.get());
		pushConstants.windowCenter = -1000.0f;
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
		xrInput.Shutdown();
		xrContext.Shutdown(); 
	}

	cudaResources.reset();

	cudaOutputImage[0].reset();
	cudaOutputImage[1].reset();

	transferFunction.reset();
	activeVolume.reset();
}

void DicomEngine::run() {
	std::cout << "Engine initialized successfully!\n";

	while (!vulkanWindow.shouldClose()) {
		FrameBegin frameBegin = beginFrame();
		if (!frameBegin.valid) {
			continue;
		}

		InputSnapshot snap = captureInput();
		FrameContext  ctx = buildFrameContext(frameBegin, snap);
		FrameOutputs  out = renderViews(frameBegin, ctx);
		presentAndSubmit(frameBegin, ctx, out);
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
	if (xrContext.IsActive() && !xrContext.GetSwapchains().empty()) {
		const auto& sc = xrContext.GetSwapchains()[0];
		cudaExtent = { sc.width, sc.height };
	} else {
		cudaExtent = vulkanSwapChain->getExtent();
	}

	for (uint32_t i = 0; i < 2; ++i) {
		cudaOutputImage[i] = std::make_unique<VulkanImage>(
			vulkanDevice, cudaExtent.width, cudaExtent.height,
			VK_FORMAT_R32G32B32A32_SFLOAT,
			VK_IMAGE_TILING_OPTIMAL,
			VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
			VMA_MEMORY_USAGE_GPU_ONLY,
			VK_IMAGE_ASPECT_COLOR_BIT, 1, true
		);

		cudaOutputImage[i]->transitionLayout(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		cudaResources->bindOutputImage(i, cudaOutputImage[i]->getWin32Handle(), cudaOutputImage[i]->getAllocationSize(), cudaExtent.width, cudaExtent.height);
	}

	cudaMipPipeline = std::make_unique<CudaMipPipeline>();
	cudaDvrPipeline = std::make_unique<CudaDvrPipeline>();
	cudaPathTracingPipeline = std::make_unique<CudaPathTracingPipeline>();
}

VkImage DicomEngine::renderView(
	VkCommandBuffer commandBuffer,
	const glm::mat4& proj,
	const glm::mat4& view,
	const FrameState& frame,
	VkExtent2D extent,
	uint32_t eyeIndex)
{
	glm::mat4 invView = glm::inverse(view);
	pushConstants.invViewProj = glm::inverse(proj * view);
	pushConstants.cameraPos = invView[3];
	pushConstants.time = frame.time;
	pushConstants.frameIndex = frameIndex;
	pushConstants.renderMode = frame.isCameraMoving ? 6 : 1;

	if (currentRenderMode == RenderMode::CudaMip || currentRenderMode == RenderMode::CudaPathTrace || currentRenderMode == RenderMode::CudaDvr) {
		CudaFrameContext cudaCtx{};
		cudaCtx.stream = cudaResources->getStream();
		cudaCtx.outputSurface = cudaResources->getOutputSurface(eyeIndex);
		cudaCtx.width = extent.width;
		cudaCtx.height = extent.height;
		cudaCtx.time = frame.time;
		cudaCtx.pc = pushConstants;
		cudaCtx.volumeTex3D = cudaResources->getVolumeTexture();
		cudaCtx.tfTex1d = cudaResources->getTransferFunctionTexture();

		if (currentRenderMode == RenderMode::CudaMip) {
			cudaMipPipeline->render(cudaCtx);
		} else if (currentRenderMode == RenderMode::CudaPathTrace) {
			cudaPathTracingPipeline->render(cudaCtx);
		} else {
			cudaDvrPipeline->render(cudaCtx);
		}

		cudaStreamSynchronize(cudaResources->getStream());
		return cudaOutputImage[eyeIndex]->getImage();
	}

	auto& activePipeline = volumePipelines[static_cast<size_t>(currentRenderMode)];
	activePipeline->recordCompute(commandBuffer, pushConstants);
	return activePipeline->getOutputImage();


}

void DicomEngine::insertViewBarrier(VkCommandBuffer commandBuffer) {
	VkMemoryBarrier barrier{};
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		0, 1, &barrier, 0, nullptr, 0, nullptr
	);
}

void DicomEngine::renderUI(VkCommandBuffer commandBuffer) {
	if (!vulkanUI) return;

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

//void HOT_PATH() {
// 
//	if (!beginFrame()) return;                         
// 
//	InputSnapshot snap = captureInput();               
//	FrameContext  ctx = buildFrameContext(snap);     
// 
//	FrameOutputs  out = renderViews(ctx);            
// 
//	presentAndSubmit(ctx, out);
// 

//}

InputSnapshot DicomEngine::captureInput() {
	InputSnapshot snap{};
	snap.blockMouse = vulkanUI && ImGui::GetIO().WantCaptureMouse;

	// GLFW
	glfwInput.packToSnapshot(snap);
	glfwInput.update();

	// OPENXR
	const XrFrameData* xrFrame = xrContext.GetActiveFrame();
	if (xrFrame && xrFrame->shouldRender && xrFrame->views.size() == 2) {
		xrInput.Update(xrFrame->predictedDisplayTime);
		xrInput.packToSnapshot(snap);

		const auto& p0 = xrFrame->views[0].pose.position;
		const auto& p1 = xrFrame->views[1].pose.position;
		const auto& q = xrFrame->views[0].pose.orientation;

		snap.headPos = 0.5f * (glm::vec3(p0.x, p0.y, p0.z) + glm::vec3(p1.x, p1.y, p1.z));
		snap.headOrientation = glm::quat(q.w, q.x, q.y, q.z);
		snap.ipdMeters = glm::distance(glm::vec3(p0.x, p0.y, p0.z), glm::vec3(p1.x, p1.y, p1.z));
	}

	return snap;
}

FrameBegin DicomEngine::beginFrame() {
	FrameBegin out{};

	// Pump platform and XR events before syncing the frame
	vulkanWindow.pollEvents();

	if (xrContext.IsActive()) {
		xrContext.PollEvents();
	}

	// OpenXR runs first to provide predictedDisplayTime for captureInput()
	if (xrContext.IsSessionRunning()) {
		out.xrFrameActive = xrContext.BeginFrame(out.xrFrame);
	}

	// Vulkan: wait on frame fence and acquire command buffer
	out.cmd = vulkanRenderer->beginFrame();
	if (out.cmd == VK_NULL_HANDLE) {
		// Window minimized or swapchain unavailable; close the XR frame so the session doesn't stall
		if (out.xrFrameActive) {
			xrContext.EndFrame(out.xrFrame);
			out.xrFrameActive = false;
		}
		out.valid = false;
		return out;
	}

	out.valid = true;
	return out;
}

FrameContext DicomEngine::buildFrameContext(const FrameBegin& frameBegin, const InputSnapshot& snap) {
	FrameContext ctx{};

	FrameState frame = inputHandler.update(snap, *camera);
	ctx.time = frame.time;
	ctx.deltaTime = frame.deltaTime;
	ctx.isCameraMoving = frame.isCameraMoving;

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

	VkExtent2D extent = vulkanSwapChain->getExtent();
	ctx.isCudaMode = (currentRenderMode == RenderMode::CudaMip ||
		currentRenderMode == RenderMode::CudaPathTrace ||
		currentRenderMode == RenderMode::CudaDvr);
	ctx.renderExtent = ctx.isCudaMode ? cudaExtent : extent;

	glm::mat4 view = camera->getViewMatrix();
	if (view != prevViewMatrix) {
		frameIndex = 0;
		prevViewMatrix = view;
	}

	constexpr uint32_t anyMorph = (256u | 1024u | 2048u);
	if ((pushConstants.clipFlags & anyMorph) != 0u && (pushConstants.clipFlags & 512u) != 0u) {
		pushConstants.morphFactor = 0.5f - 0.5f * cosf(ctx.time * 1.4f);
		frameIndex = 0;
	}

	if (frameBegin.xrFrameActive && frameBegin.xrFrame.shouldRender && frameBegin.xrFrame.views.size() == 2) {
		const auto& left = snap.hands[0];
		const auto& right = snap.hands[1];

		bool leftGrip = left.isPoseValid && left.squeeze > 0.5f;
		bool rightGrip = right.isPoseValid && right.squeeze > 0.5f;
		bool leftTrigger = left.isPoseValid && left.trigger > 0.5f;

		if (leftTrigger) {
			glm::vec3 worldPlanePos = left.position;
			glm::vec3 worldPlaneNormal = left.orientation * glm::vec3(0.0f, 0.0f, -1.0f);

			glm::mat4 invModel = glm::inverse(volumeModelMatrix);
			glm::vec3 localPlanePos = glm::vec3(invModel * glm::vec4(worldPlanePos, 1.0f));
			glm::vec3 localPlaneNormal = glm::normalize(glm::transpose(glm::mat3(volumeModelMatrix)) * worldPlaneNormal);

			pushConstants.clipPlanePos = glm::vec4(localPlanePos, 1.0f);
			pushConstants.clipPlaneNormal = glm::vec4(localPlaneNormal, 0.0f);
		} else {
			pushConstants.clipPlanePos.w = 0.0f;
		}

		if (leftGrip && rightGrip) {
			glm::vec3 midPoint = 0.5f * (left.position + right.position);
			float     currentDist = glm::max(glm::distance(left.position, right.position), 0.02f);

			if (!isTwoHandScaling) {
				isTwoHandScaling = true;
				isGrabbing = false;
				initialHandDistance = currentDist;
				initialModelMatrix = volumeModelMatrix;
				initialScaleCenter = midPoint;
			} else {
				float scaleFactor = glm::clamp(currentDist / initialHandDistance, 0.2f, 5.0f);
				glm::mat4 scaleAroundMid =
					glm::translate(glm::mat4(1.0f), midPoint) *
					glm::scale(glm::mat4(1.0f), glm::vec3(scaleFactor)) *
					glm::translate(glm::mat4(1.0f), -initialScaleCenter);
				volumeModelMatrix = scaleAroundMid * initialModelMatrix;
			}
		} else if (rightGrip) {
			glm::mat4 rightMat = glm::translate(glm::mat4(1.0f), right.position) * glm::mat4_cast(right.orientation);
			if (!isGrabbing) {
				isGrabbing = true;
				isTwoHandScaling = false;
				grabOffset = glm::inverse(rightMat) * volumeModelMatrix;
			} else {
				volumeModelMatrix = rightMat * grabOffset;
			}
		} else {
			isGrabbing = false;
			isTwoHandScaling = false;
		}

		bool rightStickClick = right.isActive && right.thumbstickClick;
		bool recenterPressed = snap.recenterPressed || (rightStickClick && !prevRightStickClick);
		prevRightStickClick = rightStickClick;

		if (!volumePositioned || recenterPressed) {
			glm::vec3 forward = snap.headOrientation * glm::vec3(0.0f, 0.0f, -1.0f);
			forward.y = 0.0f;
			forward = (glm::length(forward) > 0.001f) ? glm::normalize(forward) : glm::vec3(0.0f, 0.0f, -1.0f);

			glm::vec3 targetPos = snap.headPos + forward * 0.55f;
			float rawScale = activeVolume ? activeVolume->getPhysicalMaxSizeMeters() : 0.30f;
			float baseScale = glm::clamp(rawScale, 0.02f, 0.60f);

			volumeModelMatrix = glm::translate(glm::mat4(1.0f), targetPos) * glm::scale(glm::mat4(1.0f), glm::vec3(baseScale));
			volumePositioned = true;
		}

		frameIndex = 0;
		ctx.viewCount = 2;
		for (uint32_t eye = 0; eye < 2; ++eye) {
			ctx.views[eye].proj = OpenXRMath::createProjectionMatrix(frameBegin.xrFrame.views[eye].fov, 0.002f, 100.0f);
			ctx.views[eye].view = OpenXRMath::createViewMatrix(frameBegin.xrFrame.views[eye].pose) * volumeModelMatrix;
		}
	} else {
		float aspectRatio = static_cast<float>(extent.width) / static_cast<float>(extent.height);
		glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspectRatio, 0.002f, 100.0f);
		proj[1][1] *= -1.0f;

		ctx.viewCount = 1;
		ctx.views[0].proj = proj;
		ctx.views[0].view = view;
	}

	return ctx;
}

FrameOutputs DicomEngine::renderViews(const FrameBegin& frameBegin, const FrameContext& ctx) {
	FrameOutputs out{};

	FrameState frame{};
	frame.time = ctx.time;
	frame.deltaTime = ctx.deltaTime;
	frame.isCameraMoving = ctx.isCameraMoving;

	for (uint32_t i = 0; i < ctx.viewCount; ++i) {
		out.desktopImage = renderView(frameBegin.cmd, ctx.views[i].proj, ctx.views[i].view, frame, ctx.renderExtent, i);

		if (ctx.viewCount == 2) {
			const auto& swapchains = xrContext.GetSwapchains();
			uint32_t xrImageIndex = 0;
			if (xrContext.AcquireAndWaitSwapchainImage(i, xrImageIndex)) {
				out.xrAcquiredEye[i] = true;
				VkImage dstImage = swapchains[i].images[xrImageIndex].image;
				VkExtent2D dstExtent = { swapchains[i].width, swapchains[i].height };
				blitImageToXrSwapchain(frameBegin.cmd, out.desktopImage, ctx.renderExtent, dstImage, dstExtent);
			}

			if (i == 0 && !ctx.isCudaMode) {
				insertViewBarrier(frameBegin.cmd);
			}
		}
	}

	return out;
}

void DicomEngine::presentAndSubmit(const FrameBegin& frameBegin, const FrameContext& ctx, const FrameOutputs& out) {
	vulkanRenderer->blitToSwapChain(frameBegin.cmd, out.desktopImage);
	vulkanRenderer->beginSwapChainRenderPass(frameBegin.cmd, *vulkanRenderPass, *vulkanFramebuffers);
	frameIndex++;
	renderUI(frameBegin.cmd);
	vulkanRenderer->endSwapChainRenderPass(frameBegin.cmd);
	vulkanRenderer->endFrame();

	if (frameBegin.xrFrameActive) {
		for (uint32_t eye = 0; eye < 2; ++eye) {
			if (out.xrAcquiredEye[eye]) {
				xrContext.ReleaseSwapchainImage(eye);
			}
		}
		xrContext.EndFrame(frameBegin.xrFrame);
	}
}
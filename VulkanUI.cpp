#include "VulkanUI.h"
#include <stdexcept>
#include <array>

VulkanUI::VulkanUI(VulkanDevice& vulkanDevice, VulkanRenderPass& vulkanRenderPass, VulkanSwapChain& vulkanSwapChain, GLFWwindow* window) 
: vulkanDevice(vulkanDevice) {
	createDescriptorPool();
	
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	ImGui::StyleColorsDark();

	ImGui_ImplGlfw_InitForVulkan(window, true);

	ImGui_ImplVulkan_InitInfo initInfo{};
	initInfo.ApiVersion = VK_API_VERSION_1_4;
	initInfo.Instance = vulkanDevice.getInstance();
	initInfo.PhysicalDevice = vulkanDevice.getPhysicalDevice();
	initInfo.Device = vulkanDevice.getDevice();
	initInfo.QueueFamily = vulkanDevice.getQueueFamilies().graphicsFamily.value();
	initInfo.Queue = vulkanDevice.getGraphicsQueue();
	initInfo.PipelineCache = VK_NULL_HANDLE;
	initInfo.DescriptorPool = imguiPool;
	initInfo.MinImageCount = 2;
	initInfo.ImageCount = static_cast<uint32_t>(vulkanSwapChain.getImageViews().size());

	initInfo.PipelineInfoMain.RenderPass = vulkanRenderPass.getRenderPass();
	initInfo.PipelineInfoMain.Subpass = 0;
	initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

	if (!ImGui_ImplVulkan_Init(&initInfo)) {
		throw std::runtime_error("VulkanUI: Failed to initialize ImGui Vulkan backend");
	}

}

VulkanUI::~VulkanUI() noexcept {
	vkDeviceWaitIdle(vulkanDevice.getDevice());
	ImGui_ImplVulkan_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	if (imguiPool != VK_NULL_HANDLE) {
		vkDestroyDescriptorPool(vulkanDevice.getDevice(), imguiPool, nullptr);
		imguiPool = VK_NULL_HANDLE;
	}
}

void VulkanUI::createDescriptorPool() {
	std::array<VkDescriptorPoolSize, 11> poolSizes = {
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
		VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
	};

	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
	poolInfo.maxSets = 100 * static_cast<uint32_t>(poolSizes.size());
	poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
	poolInfo.pPoolSizes = poolSizes.data();

	if (vkCreateDescriptorPool(vulkanDevice.getDevice(), &poolInfo, nullptr, &imguiPool) != VK_SUCCESS) {
		throw std::runtime_error("VulkanUI: Failed to create ImGui descriptor pool!");
	}
}

void VulkanUI::beginFrame() {
	ImGui_ImplVulkan_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
}

void VulkanUI::renderUI(UIState& state, std::vector<TFControlPoint>& tfPoints) {

	renderDicomControls(state);

	renderTransferFunctionControls(state, tfPoints);

	bool showDemo = true;
	ImGui::ShowDemoWindow(&showDemo);
}

float sampleTFCurve(const std::vector<TFControlPoint>& points, float x) {
	if (points.empty()) return 0.0f;
	if (x <= points.front().x) return points.front().y;
	if (x >= points.back().x) return points.back().y;

	for (size_t i = 0; i + 1 < points.size(); ++i) {
		if (x >= points[i].x && x <= points[i + 1].x) {
			float dx = points[i + 1].x - points[i].x;
			if (dx < 0.00001f) return points[i].y;
			float t = (x - points[i].x) / dx;
			return points[i].y + t * (points[i + 1].y - points[i].y);
		}
	}
	return 0.0f;
}

void VulkanUI::renderDicomControls(UIState& state) {
	ImGui::Begin("DICOM Volumetric Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Text("performance: %.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
	ImGui::Text("samples: %u", state.sampleCount);
	ImGui::Separator();

	ImGui::Text("(HU):");

	bool changed = false;
	changed |= ImGui::SliderFloat("(Center)", &state.pushConstants.windowCenter, -1000.0f, 1500.0f, "%.0f HU");
	changed |= ImGui::SliderFloat("(Width)", &state.pushConstants.windowWidth, 1.0f, 4000.0f, "%.0f HU");

	if (changed) {
		state.windowingChanged = true;
	}

	ImGui::End();
}

void VulkanUI::renderTransferFunctionControls(UIState& state, std::vector<TFControlPoint>& tfPoints) {
	ImGui::SetNextWindowPos(ImVec2(20, 220), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(400, 300), ImGuiCond_FirstUseEver);

	ImGui::Begin("Transfer Functions Controls", nullptr, 0);
	ImGui::Text("Tutaj bedzie edytor rampy / krzywych");

	const float padding = 8.0f;

	ImVec2 rawCursorPos = ImGui::GetCursorScreenPos();
	ImVec2 canvasP0 = ImVec2(rawCursorPos.x + padding, rawCursorPos.y + padding);

	ImVec2 canvasSize = ImVec2(ImGui::GetContentRegionAvail().x - padding * 2.0f, 150.0f);

	if (canvasSize.x < 50.0f) canvasSize.x = 50.f;
	ImVec2 canvasP1 = ImVec2(canvasP0.x + canvasSize.x, canvasP0.y + canvasSize.y);

	ImDrawList* drawList = ImGui::GetWindowDrawList();

	drawList->AddRectFilled(canvasP0, canvasP1, IM_COL32(18, 22, 28, 255));
	drawList->AddRect(canvasP0, canvasP1, IM_COL32(255, 255, 255, 255));

	float midY = canvasP0.y + canvasSize.y * 0.5f;
	drawList->AddLine(ImVec2(canvasP0.x, midY), ImVec2(canvasP1.x, midY), IM_COL32(40, 50, 65, 255), 1.0f);

	for (uint32_t i = 1; i <= 3; i++) {
		float gridX = canvasP0.x + canvasSize.x * (i * 0.25f);
		drawList->AddLine(ImVec2(gridX, canvasP0.y), ImVec2(gridX, canvasP1.y), IM_COL32(40, 50, 65, 255), 1.0f);
	}

	ImGui::SetCursorScreenPos(canvasP0);
	ImGui::InvisibleButton("TFHitbox", canvasSize);

	ImGuiIO& io = ImGui::GetIO();
	bool isHovered = ImGui::IsItemHovered();
	ImVec2 mousePos = io.MousePos;

	static int draggedPoint = -1;
	bool pointsChanged = false;

	if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		float minDistance = 10.0f;
		draggedPoint = -1;

		for (size_t i = 0; i < tfPoints.size(); i++) {
			ImVec2 ptScreen = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x,
				canvasP1.y - tfPoints[i].y * canvasSize.y);
			float distance = sqrtf((mousePos.x - ptScreen.x) * (mousePos.x - ptScreen.x) + (mousePos.y - ptScreen.y) * (mousePos.y - ptScreen.y));
			if (distance < minDistance) {
				draggedPoint = static_cast<int>(i);
				minDistance = distance;
			}
		}

		if (draggedPoint == -1) {
			float normX = std::clamp((mousePos.x - canvasP0.x) / canvasSize.x, 0.0f, 1.0f);
			float normY = std::clamp((canvasP1.y - mousePos.y) / canvasSize.y, 0.0f, 1.0f);

			glm::vec3 defaultColor = glm::vec3(1.0f, 1.0f, 1.0f);
			tfPoints.push_back({ normX, normY, defaultColor });

			std::sort(tfPoints.begin(), tfPoints.end(), [](const TFControlPoint& a, const TFControlPoint& b) {
				return a.x < b.x;
				});

			for (size_t i = 0; i < tfPoints.size(); i++) {
				if (std::abs(tfPoints[i].x - normX) < 0.001f) {
					draggedPoint = static_cast<int>(i);
					break;
				}
			}
			pointsChanged = true;
		}
	}

	if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && tfPoints.size() > 2) {
		for (size_t i = 0; i < tfPoints.size(); i++) {
			if (i == 0 || i == tfPoints.size() - 1) continue;

			ImVec2 ptScreen = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x,
				canvasP1.y - tfPoints[i].y * canvasSize.y);

			if (std::hypot(mousePos.x - ptScreen.x, mousePos.y - ptScreen.y) < 10.0f) {
				tfPoints.erase(tfPoints.begin() + i);
				pointsChanged = true;
				break;
			}
		}
	}

	if (draggedPoint != -1 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		float normX = std::clamp((mousePos.x - canvasP0.x) / canvasSize.x, 0.0f, 1.0f);
		float normY = std::clamp((canvasP1.y - mousePos.y) / canvasSize.y, 0.0f, 1.0f);

		if (draggedPoint == 0) {
			tfPoints[draggedPoint].x = 0.0f;
		} else if (draggedPoint == static_cast<int>(tfPoints.size() - 1)) {
			tfPoints[draggedPoint].x = 1.0f;
		} else {
			float prevX = tfPoints[draggedPoint - 1].x + 0.005f;
			float nextX = tfPoints[draggedPoint + 1].x - 0.005f;
			tfPoints[draggedPoint].x = std::clamp(normX, prevX, nextX);
		}
		tfPoints[draggedPoint].y = normY;
		pointsChanged = true;

	}

	if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
		draggedPoint = -1;
	}

	if (pointsChanged) {
		state.tfChanged = true;
	}

	for (size_t i = 0; i + 1 < tfPoints.size(); i++) {
		ImVec2 p0 = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x, canvasP1.y - tfPoints[i].y * canvasSize.y);
		ImVec2 p1 = ImVec2(canvasP0.x + tfPoints[i + 1].x * canvasSize.x, canvasP1.y - tfPoints[i + 1].y * canvasSize.y);
		drawList->AddLine(p0, p1, IM_COL32(64, 224, 208, 255), 2.0f);
	}

	for (size_t i = 0; i < tfPoints.size(); i++) {
		ImVec2 pt = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x,
			canvasP1.y - tfPoints[i].y * canvasSize.y);

		ImU32 color = (static_cast<int>(i) == draggedPoint)
			? IM_COL32(64, 224, 208, 255)
			: IM_COL32(255, 255, 255, 255);

		drawList->AddCircleFilled(pt, 5.0f, color);
		drawList->AddCircle(pt, 6.0f, IM_COL32(0, 0, 0, 255));
	}




	const float gradientHeight = 22.0f;
	const float spacing = 6.0f;

	ImVec2 gradP0 = ImVec2(canvasP0.x, canvasP1.y + spacing);
	ImVec2 gradP1 = ImVec2(canvasP1.x, gradP0.y + gradientHeight);

	drawList->AddRectFilled(gradP0, gradP1, IM_COL32(20, 20, 20, 255));

	for (size_t i = 0; i + 1 < tfPoints.size(); i++) {
		float xStart = gradP0.x + tfPoints[i].x * canvasSize.x;
		float xEnd = gradP0.x + tfPoints[i + 1].x * canvasSize.x;

		ImU32 colA = IM_COL32(
			static_cast<int>(tfPoints[i].color.r * 255.0f),
			static_cast<int>(tfPoints[i].color.g * 255.0f),
			static_cast<int>(tfPoints[i].color.b * 255.0f),
			255
		);
		ImU32 colB = IM_COL32(
			static_cast<int>(tfPoints[i + 1].color.r * 255.0f),
			static_cast<int>(tfPoints[i + 1].color.g * 255.0f),
			static_cast<int>(tfPoints[i + 1].color.b * 255.0f),
			255
		);

		drawList->AddRectFilledMultiColor(
			ImVec2(xStart, gradP0.y),
			ImVec2(xEnd, gradP1.y),
			colA, colB, colB, colA
		);

	}

	drawList->AddRect(gradP0, gradP1, IM_COL32(150, 150, 150, 255));

	ImGui::SetCursorScreenPos(ImVec2(canvasP0.x, gradP1.y + 10.0f));

	static int selectedPoint = 0;
	if (draggedPoint != -1) {
		selectedPoint = draggedPoint;
	}

	if (selectedPoint >= 0 && selectedPoint < static_cast<int>(tfPoints.size())) {
		float col[3] = {
			tfPoints[selectedPoint].color.r,
			tfPoints[selectedPoint].color.g,
			tfPoints[selectedPoint].color.b
		};

		ImGui::Text("Kolor wezla %d (HU: %.0f%%):", selectedPoint, tfPoints[selectedPoint].x * 100.0f);
		ImGui::SameLine();
		if (ImGui::ColorEdit3("##NodeColor", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
			tfPoints[selectedPoint].color = glm::vec3(col[0], col[1], col[2]);
			state.tfChanged = true;
		}
	}

	const float minHU = -1000.0f;
	const float maxHU = 1500.0f;

	const int numTicks = 5;
	for (int i = 0; i < numTicks; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
		float tickX = gradP0.x + t * canvasSize.x;
		float huValue = minHU + t * (maxHU - minHU);

		char label[32];
		snprintf(label, sizeof(label), "%.0f", huValue);

		// Drobna pionowa kreseczka pod paskiem
		drawList->AddLine(ImVec2(tickX, gradP1.y), ImVec2(tickX, gradP1.y + 4.0f), IM_COL32(180, 180, 180, 255));

		// Wyśrodkowanie tekstu względem kreseczki
		ImVec2 textSize = ImGui::CalcTextSize(label);
		float textX = tickX - textSize.x * 0.5f;

		// Zabezpieczenie, żeby skrajne napisy nie wychodziły poza krawędzie okna
		if (i == 0) textX = gradP0.x;
		if (i == numTicks - 1) textX = gradP1.x - textSize.x;

		drawList->AddText(ImVec2(textX, gradP1.y + 6.0f), IM_COL32(160, 160, 160, 255), label);
	}

	// Znacznik punktu 0 HU (Woda / Linia bazowa tkanek miękkich)
	float zeroNorm = (0.0f - minHU) / (maxHU - minHU);
	if (zeroNorm >= 0.0f && zeroNorm <= 1.0f) {
		float zeroX = canvasP0.x + zeroNorm * canvasSize.x;
		// Subtelna przerywana / ciemna linia biegnąca w górę przez cały canvas
		drawList->AddLine(ImVec2(zeroX, canvasP0.y), ImVec2(zeroX, canvasP1.y), IM_COL32(80, 100, 130, 180), 1.0f);
	}

	// Przesuwamy kursor layoutu ImGui w dół (uwzględniając miejsce na tekst osi)
	ImGui::SetCursorScreenPos(ImVec2(canvasP0.x, gradP1.y + 26.0f));


	ImGui::End();
}


void VulkanUI::endFrame(VkCommandBuffer commandBuffer) {
	ImGui::Render();
	ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commandBuffer);
}
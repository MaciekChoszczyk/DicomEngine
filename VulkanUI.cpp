#include "VulkanUI.h"
#include <FileDialog.h>

#include <nlohmann/json.hpp>

#include <stdexcept>
#include <array>
#include <filesystem>
#include <fstream>
#include <vector>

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

void VulkanUI::renderDicomControls(UIState& state) {
	ImGui::Begin("DICOM Volumetric Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::BeginDisabled(state.isLoadingVolume);
	if (ImGui::Button("Open Folder (DICOM / JP2)")) {
		if (auto selected = FileDialog::openFolder()) {
			state.requestedVolumePath = *selected;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Open File (.dcm / .nii)")) {
		if (auto selected = FileDialog::openFile()) {
			state.requestedVolumePath = *selected;
		}
	}
	ImGui::EndDisabled();

	if (state.isLoadingVolume) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Loading volume...");
	}

	ImGui::Text("performance: %.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
	ImGui::Text("samples: %u", state.sampleCount);
	ImGui::Separator();

	ImGui::Text("(HU):");

	bool changed = false;
	changed |= ImGui::SliderFloat("(Center)", &state.pushConstants.windowCenter, -1000.0f, 2500.0f, "%.0f HU");
	changed |= ImGui::SliderFloat("(Width)", &state.pushConstants.windowWidth, 1.0f, 4000.0f, "%.0f HU");

	if (changed) {
		state.windowingChanged = true;
	}

	ImGui::Separator();
	ImGui::Text("(Clipping Planes):");

	bool clipChanged = false;
	bool cutX = (state.pushConstants.clipFlags & 1u) != 0;
	bool cutY = (state.pushConstants.clipFlags & 2u) != 0;
	bool cutZ = (state.pushConstants.clipFlags & 4u) != 0;
	bool invert = (state.pushConstants.clipFlags & 8u) != 0;

	if (ImGui::Checkbox("X Axis", &cutX)) {
		state.pushConstants.clipFlags ^= 1u;
		clipChanged = true;
	}
	if (cutX) {
		clipChanged |= ImGui::SliderFloat("Offset X", &state.pushConstants.clipOffsets.x, -1.0f, 1.0f, "%.2f");
	}

	if (ImGui::Checkbox("Y Axis", &cutY)) {
		state.pushConstants.clipFlags ^= 2u;
		clipChanged = true;
	}
	if (cutY) {
		clipChanged |= ImGui::SliderFloat("Offset Y", &state.pushConstants.clipOffsets.y, -1.0f, 1.0f, "%.2f");
	}

	if (ImGui::Checkbox("Z Axis", &cutZ)) {
		state.pushConstants.clipFlags ^= 4u;
		clipChanged = true;
	}
	if (cutZ) {
		clipChanged |= ImGui::SliderFloat("Offset Z", &state.pushConstants.clipOffsets.z, -1.0f, 1.0f, "%.2f");
	}

	if ((state.pushConstants.clipFlags & 0x7u) != 0) {
		if (ImGui::Checkbox("(Invert)", &invert)) {
			state.pushConstants.clipFlags ^= 8u;
			clipChanged = true;
		}

		ImGui::SameLine();
		if (ImGui::Button("Reset")) {
			state.pushConstants.clipFlags = 0u;
			state.pushConstants.clipOffsets = glm::vec4(0.0f);
			clipChanged = true;
		}
	}

	bool keepBlock = (state.pushConstants.clipFlags & 16u) != 0;
	if (ImGui::Checkbox("OR / AND", &keepBlock)) {
		state.pushConstants.clipFlags ^= 16u;
		clipChanged = true;
	}

	ImGui::Separator();
	ImGui::Text("(Special SDF Cuts):");

	bool torusActive = (state.pushConstants.clipFlags & 32u) != 0;
	bool gyroidActive = (state.pushConstants.clipFlags & 64u) != 0;
	bool circularActive = (state.pushConstants.clipFlags & 128u) != 0;

	if (ImGui::Checkbox("Circular Cut", &circularActive)) {
		state.pushConstants.clipFlags &= ~(0x07u | 32u | 64u);
		state.pushConstants.clipFlags ^= 128u;
		clipChanged = true;
	}
	ImGui::SameLine();
	if (ImGui::Checkbox("Torus (Donut)", &torusActive)) {
		state.pushConstants.clipFlags &= ~(0x07u | 64u | 128u);
		state.pushConstants.clipFlags ^= 32u;
		clipChanged = true;
	}
	ImGui::SameLine();
	if (ImGui::Checkbox("Gyroid 3D", &gyroidActive)) {
		state.pushConstants.clipFlags &= ~(0x07u | 32u | 128u);
		state.pushConstants.clipFlags ^= 64u;
		clipChanged = true;
	}

	if (circularActive) {
		clipChanged |= ImGui::SliderFloat("Sweep Angle (0-360)", &state.pushConstants.clipOffsets.x, -1.0f, 1.0f, "%.2f");
		clipChanged |= ImGui::SliderFloat("Rotation (360 deg)", &state.pushConstants.clipOffsets.y, -1.0f, 1.0f, "%.2f");
		clipChanged |= ImGui::SliderFloat("X-Axis Center", &state.pushConstants.clipOffsets.z, -1.0f, 1.0f, "%.2f");
	} else if (torusActive || gyroidActive) {
		clipChanged |= ImGui::SliderFloat(torusActive ? "Torus Radius" : "Gyroid Density", &state.pushConstants.clipOffsets.x, -1.0f, 1.0f, "%.2f");
		clipChanged |= ImGui::SliderFloat(torusActive ? "Tube Thickness" : "Wall Thickness", &state.pushConstants.clipOffsets.w, -1.0f, 1.0f, "%.2f");
	}

	if ((state.pushConstants.clipFlags & 0xE0u) != 0) {
		if (ImGui::Checkbox("Invert Shape", &invert)) {
			state.pushConstants.clipFlags ^= 8u;
			clipChanged = true;
		}
	}

	ImGui::Separator();
	ImGui::Text("(Volumetric Morphing):");

	bool morphDonut = (state.pushConstants.clipFlags & 256u) != 0;
	bool morphTwist = (state.pushConstants.clipFlags & 1024u) != 0;
	bool morphSphere = (state.pushConstants.clipFlags & 2048u) != 0;
	bool morphAnim = (state.pushConstants.clipFlags & 512u) != 0;

	if (ImGui::Checkbox("Donut", &morphDonut)) {
		state.pushConstants.clipFlags &= ~(1024u | 2048u);
		state.pushConstants.clipFlags ^= 256u;
		clipChanged = true;
	}
	ImGui::SameLine();
	if (ImGui::Checkbox("DNA Twist", &morphTwist)) {
		state.pushConstants.clipFlags &= ~(256u | 2048u);
		state.pushConstants.clipFlags ^= 1024u;
		clipChanged = true;
	}
	ImGui::SameLine();
	if (ImGui::Checkbox("Spherize", &morphSphere)) {
		state.pushConstants.clipFlags &= ~(256u | 1024u);
		state.pushConstants.clipFlags ^= 2048u;
		clipChanged = true;
	}

	if ((state.pushConstants.clipFlags & (256u | 1024u | 2048u)) != 0) {
		if (ImGui::Checkbox("Auto-Animate", &morphAnim)) {
			state.pushConstants.clipFlags ^= 512u;
			clipChanged = true;
		}
		if (!morphAnim) {
			clipChanged |= ImGui::SliderFloat("Morph Progress", &state.pushConstants.morphFactor, 0.0f, 1.0f, "%.2f");
		}
	}


	if (clipChanged) {
		state.windowingChanged = true;
	}

	ImGui::End();
}

void VulkanUI::renderTransferFunctionControls(UIState& state, std::vector<TFControlPoint>& tfPoints) {
	ImGui::SetNextWindowPos(ImVec2(20, 220), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(460, 320), ImGuiCond_FirstUseEver);

	ImGui::Begin("Transfer Functions Controls", nullptr, 0);

	struct QuickPreset {
		std::string name;
		float windowCenter;
		float windowWidth;
		std::vector<TFControlPoint> points;
	};

	static std::vector<QuickPreset> presets;
	static int selectedPreset = -1;
	static bool presetsLoaded = false;

	auto reloadPresets = [&]() {
		presets.clear();
		selectedPreset = -1;
		namespace fs = std::filesystem;
		if (!fs::exists("presets")) return;

		for (const auto& entry : fs::directory_iterator("presets")) {
			if (entry.path().extension() != ".json") continue;
			std::ifstream f(entry.path());
			if (!f.is_open()) continue;

			try {
				nlohmann::json j;
				f >> j;
				for (const auto& item : j["presets"]) {
					QuickPreset p;
					p.name = item.value("name", "Preset");
					p.windowCenter = item.value("windowCenter", 500.0f);
					p.windowWidth = item.value("windowWidth", 1500.0f);
					for (const auto& pt : item["tfPoints"]) {
						float x = pt.value("x", pt.value("pos", 0.0f));
						float y = pt.value("y", pt.value("alpha", 0.0f));
						auto c = pt["color"];
						p.points.push_back({ x, y, glm::vec3(c[0], c[1], c[2]) });
					}
					if (p.points.size() >= 2) presets.push_back(std::move(p));
				}
			}
			catch (...) {}
		}
		};

	if (!presetsLoaded) {
		reloadPresets();
		presetsLoaded = true;
	}

	const char* preview = (selectedPreset >= 0 && selectedPreset < (int)presets.size())
		? presets[selectedPreset].name.c_str()
		: "Select Preset...";

	ImGui::SetNextItemWidth(250.0f);
	if (ImGui::BeginCombo("##QuickPresets", preview)) {
		for (int i = 0; i < (int)presets.size(); ++i) {
			if (ImGui::Selectable(presets[i].name.c_str(), selectedPreset == i)) {
				selectedPreset = i;
				tfPoints = presets[i].points;
				state.pushConstants.windowCenter = presets[i].windowCenter;
				state.pushConstants.windowWidth = presets[i].windowWidth;
				state.tfChanged = true;
				state.windowingChanged = true;
			}
		}
		ImGui::EndCombo();
	}

	ImGui::SameLine();
	if (ImGui::Button("Reload")) {
		reloadPresets();
	}

	ImGui::SameLine();
	if (ImGui::Button("Save")) {
		nlohmann::json root;
		if (std::filesystem::exists("presets/custom.json")) {
			std::ifstream in("presets/custom.json");
			try { in >> root; }
			catch (...) {}
		}
		if (!root.contains("presets")) root["presets"] = nlohmann::json::array();

		nlohmann::json item;
		item["name"] = "Custom_" + std::to_string(presets.size() + 1);
		item["windowCenter"] = state.pushConstants.windowCenter;
		item["windowWidth"] = state.pushConstants.windowWidth;
		for (const auto& pt : tfPoints) {
			item["tfPoints"].push_back({
				{ "x", pt.x },
				{ "y", pt.y },
				{ "color", { pt.color.r, pt.color.g, pt.color.b } }
				});
		}
		root["presets"].push_back(item);

		std::filesystem::create_directories("presets");
		std::ofstream out("presets/custom.json");
		out << root.dump(2);
		reloadPresets();
		if (!presets.empty()) {
			selectedPreset = static_cast<int>(presets.size()) - 1;
		}
	}
	ImGui::Separator();


	ImGui::Text("Opacity Curve Editor (LMB: Add/Move, RMB: Remove)");

	const float padding = 8.0f;
	const float minHU = state.histMinHU; // sztywne -1024.0f
	const float maxHU = state.histMaxHU; // sztywne  3072.0f
	const float safeWidth = std::max(maxHU - minHU, 1.0f);

	ImVec2 rawCursorPos = ImGui::GetCursorScreenPos();
	ImVec2 canvasP0 = ImVec2(rawCursorPos.x + padding, rawCursorPos.y + padding);
	ImVec2 canvasSize = ImVec2(ImGui::GetContentRegionAvail().x - padding * 2.0f, 150.0f);
	if (canvasSize.x < 50.0f) canvasSize.x = 50.0f;
	ImVec2 canvasP1 = ImVec2(canvasP0.x + canvasSize.x, canvasP0.y + canvasSize.y);

	ImDrawList* drawList = ImGui::GetWindowDrawList();

	// 1. Tło canvasu
	drawList->AddRectFilled(canvasP0, canvasP1, IM_COL32(18, 22, 28, 255));

	// 2. Sztywny histogram HU (1:1 na cały zakres [-1024, 3072])
	if (!state.huHistogram.empty()) {
		const int numBars = 128;
		const float barWidth = canvasSize.x / static_cast<float>(numBars);
		const int totalBins = static_cast<int>(state.huHistogram.size());

		for (int i = 0; i < numBars; ++i) {
			int bin0 = (i * totalBins) / numBars;
			int bin1 = std::min(((i + 1) * totalBins) / numBars, totalBins - 1);

			float peak = 0.0f;
			for (int b = bin0; b <= bin1; ++b) {
				peak = std::max(peak, state.huHistogram[b]);
			}

			float h = peak * (canvasSize.y - 4.0f);
			if (h <= 0.5f) continue;

			float x0 = canvasP0.x + i * barWidth;
			float x1 = x0 + std::max(barWidth, 1.0f);
			drawList->AddRectFilled(ImVec2(x0, canvasP1.y - h), ImVec2(x1, canvasP1.y), IM_COL32(110, 140, 180, 65));
		}
	}

	// 3. Siatka co 10% (9 linii wewnętrznych) + linia 50% w pionie
	float midY = canvasP0.y + canvasSize.y * 0.5f;
	drawList->AddLine(ImVec2(canvasP0.x, midY), ImVec2(canvasP1.x, midY), IM_COL32(40, 50, 65, 255), 1.0f);

	for (int i = 1; i < 10; ++i) {
		float gridX = canvasP0.x + canvasSize.x * (i * 0.1f);
		drawList->AddLine(ImVec2(gridX, canvasP0.y), ImVec2(gridX, canvasP1.y), IM_COL32(40, 50, 65, 180), 1.0f);
	}

	// Znacznik 0 HU (Woda / tkanki miękkie)
	float zeroNorm = (0.0f - minHU) / (maxHU - minHU);
	if (zeroNorm >= 0.0f && zeroNorm <= 1.0f) {
		float zeroX = canvasP0.x + zeroNorm * canvasSize.x;
		drawList->AddLine(ImVec2(zeroX, canvasP0.y), ImVec2(zeroX, canvasP1.y), IM_COL32(90, 130, 180, 200), 1.5f);
	}

	drawList->AddRect(canvasP0, canvasP1, IM_COL32(255, 255, 255, 255));

	// 4. Interakcja myszką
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
			float distance = std::hypot(mousePos.x - ptScreen.x, mousePos.y - ptScreen.y);
			if (distance < minDistance) {
				draggedPoint = static_cast<int>(i);
				minDistance = distance;
			}
		}

		if (draggedPoint == -1) {
			float normX = std::clamp((mousePos.x - canvasP0.x) / canvasSize.x, 0.0f, 1.0f);
			float normY = std::clamp((canvasP1.y - mousePos.y) / canvasSize.y, 0.0f, 1.0f);

			tfPoints.push_back({ normX, normY, glm::vec3(1.0f, 1.0f, 1.0f) });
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
		for (size_t i = 1; i + 1 < tfPoints.size(); i++) {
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

	// Tooltip z dokładnym HU pod kursorem myszy (super przydatne na Live Demo!)
	if (isHovered) {
		float hoverNormX = std::clamp((mousePos.x - canvasP0.x) / canvasSize.x, 0.0f, 1.0f);
		float hoverNormY = std::clamp((canvasP1.y - mousePos.y) / canvasSize.y, 0.0f, 1.0f);
		float hoverHU = minHU + hoverNormX * (maxHU - minHU);
		ImGui::SetTooltip("HU: %.0f | Alpha: %.2f", hoverHU, hoverNormY);
	}

	// 5. Rysowanie krzywej i punktów
	for (size_t i = 0; i + 1 < tfPoints.size(); i++) {
		ImVec2 p0 = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x, canvasP1.y - tfPoints[i].y * canvasSize.y);
		ImVec2 p1 = ImVec2(canvasP0.x + tfPoints[i + 1].x * canvasSize.x, canvasP1.y - tfPoints[i + 1].y * canvasSize.y);
		drawList->AddLine(p0, p1, IM_COL32(64, 224, 208, 255), 2.0f);
	}

	for (size_t i = 0; i < tfPoints.size(); i++) {
		ImVec2 pt = ImVec2(canvasP0.x + tfPoints[i].x * canvasSize.x, canvasP1.y - tfPoints[i].y * canvasSize.y);
		ImU32 color = (static_cast<int>(i) == draggedPoint)
			? IM_COL32(64, 224, 208, 255)
			: IM_COL32(255, 255, 255, 255);

		drawList->AddCircleFilled(pt, 5.0f, color);
		drawList->AddCircle(pt, 6.0f, IM_COL32(0, 0, 0, 255));
	}

	// 6. Pasek gradientu kolorów
	const float gradientHeight = 20.0f;
	const float spacing = 6.0f;
	ImVec2 gradP0 = ImVec2(canvasP0.x, canvasP1.y + spacing);
	ImVec2 gradP1 = ImVec2(canvasP1.x, gradP0.y + gradientHeight);

	drawList->AddRectFilled(gradP0, gradP1, IM_COL32(20, 20, 20, 255));
	for (size_t i = 0; i + 1 < tfPoints.size(); i++) {
		float xStart = gradP0.x + tfPoints[i].x * canvasSize.x;
		float xEnd = gradP0.x + tfPoints[i + 1].x * canvasSize.x;

		ImU32 colA = IM_COL32(static_cast<int>(tfPoints[i].color.r * 255.0f), static_cast<int>(tfPoints[i].color.g * 255.0f), static_cast<int>(tfPoints[i].color.b * 255.0f), 255);
		ImU32 colB = IM_COL32(static_cast<int>(tfPoints[i + 1].color.r * 255.0f), static_cast<int>(tfPoints[i + 1].color.g * 255.0f), static_cast<int>(tfPoints[i + 1].color.b * 255.0f), 255);

		drawList->AddRectFilledMultiColor(ImVec2(xStart, gradP0.y), ImVec2(xEnd, gradP1.y), colA, colB, colB, colA);
	}
	drawList->AddRect(gradP0, gradP1, IM_COL32(150, 150, 150, 255));

	// 7. Podziałka co 10% (11 znaczników: od -1000 do 2000 HU co 300 HU)
	const int numTicks = 11;
	for (int i = 0; i < numTicks; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
		float tickX = gradP0.x + t * canvasSize.x;
		float huValue = minHU + t * (maxHU - minHU);

		drawList->AddLine(ImVec2(tickX, gradP1.y), ImVec2(tickX, gradP1.y + 4.0f), IM_COL32(180, 180, 180, 255));

		// Co drugi znacznik podpisujemy tekstem (lub wszystkie, jeśli okno jest szersze niż 520px), żeby liczby się nie zlewały
		if (i % 2 == 0 || canvasSize.x > 520.0f) {
			char label[32];
			snprintf(label, sizeof(label), "%.0f", huValue);
			ImVec2 textSize = ImGui::CalcTextSize(label);
			float textX = tickX - textSize.x * 0.5f;
			if (i == 0) textX = gradP0.x;
			if (i == numTicks - 1) textX = gradP1.x - textSize.x;

			drawList->AddText(ImVec2(textX, gradP1.y + 6.0f), IM_COL32(160, 160, 160, 255), label);
		}
	}

	// 8. Edycja wybranego węzła (poniżej etykiet osi HU!)
	ImGui::SetCursorScreenPos(ImVec2(canvasP0.x, gradP1.y + 24.0f));

	static int selectedPoint = 0;
	if (draggedPoint != -1) {
		selectedPoint = draggedPoint;
	}

	if (selectedPoint >= 0 && selectedPoint < static_cast<int>(tfPoints.size())) {
		float col[3] = { tfPoints[selectedPoint].color.r, tfPoints[selectedPoint].color.g, tfPoints[selectedPoint].color.b };
		float nodeHU = minHU + tfPoints[selectedPoint].x * (maxHU - minHU);

		ImGui::Text("Node %d (%.0f HU | Alpha: %.2f):", selectedPoint, nodeHU, tfPoints[selectedPoint].y);
		ImGui::SameLine();
		if (ImGui::ColorEdit3("##NodeColor", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
			tfPoints[selectedPoint].color = glm::vec3(col[0], col[1], col[2]);
			state.tfChanged = true;
		}
	}

	ImGui::End();
}


void VulkanUI::endFrame(VkCommandBuffer commandBuffer) {
	ImGui::Render();
	ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commandBuffer);
}
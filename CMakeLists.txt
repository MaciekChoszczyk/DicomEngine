cmake_minimum_required (VERSION 3.20)

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

project ("DicomEngine" VERSION 1.0.0 LANGUAGES CXX CUDA)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_STANDARD 20)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_ARCHITECTURES native)

find_package(Vulkan REQUIRED)
find_package(GDCM REQUIRED)
find_package(OpenJPEG REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CUDAToolkit REQUIRED)
find_package(OpenXR CONFIG REQUIRED)

find_program(GLSLC glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin REQUIRED)

set(SHADERS
    "shaders/MIP.frag"
    "shaders/dvr.frag"
    "shaders/pathtrace.comp"
    "shaders/MIP.comp"
    "shaders/DVR.comp"
    "shaders/P.comp"
)

set(SPV_SHADERS "")

foreach(SHADER ${SHADERS})
    get_filename_component(SHADER_NAME ${SHADER} NAME)
    set(SPIRV_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER_NAME}.spv")
    
    add_custom_command(
        OUTPUT ${SPIRV_OUTPUT}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        COMMAND ${GLSLC} "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}" -o "${SPIRV_OUTPUT}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}"
        COMMENT "Compiling shader: ${SHADER} -> ${SPIRV_OUTPUT}"
    )
    
    list(APPEND SPV_SHADERS ${SPIRV_OUTPUT})
endforeach()

add_executable(DicomEngine 
    "main.cpp"
    "DicomEngine.cpp" 
    "DicomEngine.h"
    "DicomLoader.cpp"
    "DicomLoader.h"
    "platform/glfw/VulkanWindow.h" 
    "platform/glfw/VulkanWindow.cpp"
    "VulkanDevice.h"
    "VulkanDevice.cpp"
    "VulkanSwapChain.h"
    "VulkanSwapChain.cpp"
    "VulkanRenderPass.h"
    "VulkanRenderPass.cpp"
    "VulkanFramebuffers.h"
    "VulkanFramebuffers.cpp"
    ${SPV_SHADERS}
    "VulkanRenderer.h" 
    "VulkanRenderer.cpp" 
    "VulkanBuffer.h"
    "VulkanBuffer.cpp" 
    "VulkanImage.h"
    "VulkanImage.cpp" 
    "VulkanTypes.h" 
    "Camera.h" 
    "platform/glfw/GlfwInput.h" 
    "platform/glfw/GlfwInput.cpp" 
    "Camera.cpp"
    "VulkanComputePipeline.h"
    "VulkanComputePipeline.cpp"
    "VulkanUI.h"
    "VulkanUI.cpp"
    "VolumeTexture3D.h"
    "VolumeTexture3D.cpp"
    "TransferFunction.h"
    "TransferFunction.cpp"
    "denoiser/OptixDenoiserWrapper.h"
    "denoiser/OptixDenoiserWrapper.cpp"
    "vulkanPipelines/IVolumePipeline.h"
    "vulkanPipelines/MipPipeline.h"
    "vulkanPipelines/MipPipeline.cpp"
    "vulkanPipelines/DvrPipeline.h"
    "vulkanPipelines/DvrPipeline.cpp"
    "vulkanPipelines/PathTraceRawPipeline.h"
    "vulkanPipelines/PathTraceRawPipeline.cpp"
    "cudaPipelines/ICudaVolumePipeline.h"
    "cuda/CudaResources.h"
    "cuda/CudaResources.cpp"
    "cuda/CudaTypes.h"
    "cudaPipelines/CudaMipPipeline.h"
    "cudaPipelines/CudaMipPipeline.cu"
    "cudaPipelines/CudaDvrPipeline.h"
    "cudaPipelines/CudaDvrPipeline.cu"
    "cudaPipelines/CudaPathTracingPipeline.h"
    "cudaPipelines/CudaPathTracingPipeline.cu"
    "input/InputHandler.h"
    "input/InputHandler.cpp"
    "FileDialog.h"
    "FileDialog.cpp"
    "VolumeScene.h"
    "VolumeScene.cpp"
    "openxr/OpenXRContext.h"
    "openxr/OpenXRContext.cpp"
    "openxr/OpenXRInput.h"
    "openxr/OpenXRInput.cpp"
    "input/InputSnapshot.h"
    "input/InputSnapshot.cpp"
)

add_custom_command(TARGET DicomEngine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        "$<TARGET_FILE_DIR:DicomEngine>/shaders"
)

add_custom_command(TARGET DicomEngine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/presets"
        "$<TARGET_FILE_DIR:DicomEngine>/presets"
)

add_custom_command(TARGET DicomEngine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/openxr/layers"
        "$<TARGET_FILE_DIR:DicomEngine>/xr_layers"
)

target_include_directories(DicomEngine PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${Vulkan_INCLUDE_DIRS}
    ${GDCM_INCLUDE_DIRS}
    "C:/ProgramData/NVIDIA Corporation/OptiX SDK 9.1.0/include"
    "C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v13.4/include"
)

target_compile_options(DicomEngine PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:--use_fast_math>
)

target_link_libraries(DicomEngine PUBLIC 
    Vulkan::Vulkan 
    gdcmMSFF 
    openjp2
    glfw 
    GPUOpen::VulkanMemoryAllocator
    imgui::imgui
    nlohmann_json::nlohmann_json
    CUDA::cudart
    CUDA::cuda_driver
    OpenXR::openxr_loader
)
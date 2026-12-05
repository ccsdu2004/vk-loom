add_library(loom ${LOOM_LIBRARY_TYPE}
    src/platform/WindowGlfw.cpp
    src/Camera.cpp
    src/resource/BoundingBox.cpp
    src/resource/MeshData.cpp
    src/resource/MeshDataFactory.cpp
    src/resource/DeletionQueue.cpp
    src/resource/ExternalSemaphore.cpp
    src/resource/FrameContext.cpp
    src/resource/Material.cpp
    src/resource/MaterialValidation.cpp
    src/resource/Mesh.cpp
    src/resource/ResourceHandle.cpp
    src/resource/ResourceManager.cpp
    src/resource/ResourceWrappers.cpp
    src/policy/SyncPolicies.cpp
    src/policy/LifetimePolicies.cpp
    src/policy/CullPolicies.cpp
    src/policy/SubmitPolicies.cpp
    src/policy/BackendPolicies.cpp
    src/policy/AllocatorPolicies.cpp
    src/policy/CommandPoolPolicies.cpp
    src/policy/PresentPolicies.cpp
    src/policy/PolicyServices.cpp
    src/Profile.cpp
    src/RenderGraph.cpp
    src/graph/GraphDiagnostics.cpp
    src/graph/GraphValidator.cpp
    src/graph/PassExecutor.cpp
)

if(LOOM_VULKAN_FOUND)
    target_sources(loom PRIVATE
        src/Renderer.cpp
        src/RendererDiagnostics.cpp
        src/RendererFrame.cpp
        src/RendererResources.cpp
        src/device/VulkanCommandBufferBindings.cpp
        src/device/VulkanCommandBufferCommands.cpp
        src/device/VulkanCommandBufferDescriptors.cpp
        src/device/VulkanComputePipeline.cpp
        src/device/FrameDriver.cpp
        src/device/VulkanContextBuffers.cpp
        src/device/VulkanContextDevice.cpp
        src/device/VulkanContextFrame.cpp
        src/device/VulkanContextImages.cpp
        src/device/VulkanContextRecovery.cpp
        src/device/VulkanContextSwapchain.cpp
        src/device/VulkanGpuDriven.cpp
        src/device/VulkanGraphBackend.cpp
        src/device/VulkanGraphBackendMultiPass.cpp
        src/device/VulkanGraphBackendPasses.cpp
        src/device/VulkanGraphBackendResources.cpp
        src/device/VulkanGraphBackendSwapchain.cpp
        src/device/VulkanGraphBackendTransitions.cpp
        src/device/VulkanMaterial.cpp
        src/device/VulkanMaterialDescriptors.cpp
        src/device/VulkanPipelineCache.cpp
        src/device/VulkanValidation.cpp
        src/device/RendererResourceService.cpp
        src/device/TextureService.cpp
    )
    if(LOOM_VULKAN_VALIDATION)
        target_compile_definitions(
            loom PRIVATE
            $<$<CONFIG:Debug>:LOOM_VULKAN_VALIDATION_ENABLED>
        )
    endif()
    if(LOOM_VMA_FOUND)
        target_compile_definitions(loom PRIVATE LOOM_VMA_FOUND)
        target_link_libraries(loom PRIVATE loom::vma)
    endif()
endif()

add_library(loom::loom ALIAS loom)
set_target_properties(
    loom PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom PRIVATE LOOM_SHARED LOOM_BUILDING_LOOM)
    target_compile_definitions(loom INTERFACE LOOM_SHARED)
endif()

target_compile_features(loom PUBLIC cxx_std_20)
target_include_directories(
    loom PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_include_directories(loom PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/private
)
find_package(Threads REQUIRED)
target_link_libraries(loom PUBLIC loom::glm Threads::Threads)
target_link_libraries(loom PRIVATE loom::glfw)
if(LOOM_VULKAN_FOUND)
    target_link_libraries(loom PRIVATE Vulkan::Vulkan)
endif()

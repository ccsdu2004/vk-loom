add_library(loom STATIC
    platform/WindowGlfw.cpp
    Camera.cpp
    resource/BoundingBox.cpp
    resource/MeshData.cpp
    resource/BuiltinMeshes.cpp
    resource/DeletionQueue.cpp
    resource/ExternalSemaphore.cpp
    resource/FrameContext.cpp
    resource/Material.cpp
    resource/Mesh.cpp
    resource/ResourceHandle.cpp
    resource/ResourceManager.cpp
    policy/SyncPolicies.cpp
    policy/LifetimePolicies.cpp
    policy/CullPolicies.cpp
    policy/SubmitPolicies.cpp
    policy/BackendPolicies.cpp
    policy/AllocatorPolicies.cpp
    policy/CommandPoolPolicies.cpp
    policy/PresentPolicies.cpp
    Profile.cpp
    RenderGraph.cpp
)

if(LOOM_VULKAN_FOUND)
    target_sources(loom PRIVATE
        Renderer.cpp
        device/VulkanCommandBuffer.cpp
        device/VulkanComputePipeline.cpp
        device/VulkanContext.cpp
        device/VulkanGpuDriven.cpp
        device/VulkanGraphBackend.cpp
        device/VulkanMaterial.cpp
        device/VulkanPipelineCache.cpp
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

target_compile_features(loom PUBLIC cxx_std_20)
target_include_directories(
    loom PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
    $<INSTALL_INTERFACE:include>
)
find_package(Threads REQUIRED)
target_link_libraries(loom PUBLIC loom::glm Threads::Threads)
target_link_libraries(loom PRIVATE loom::glfw)
if(LOOM_VULKAN_FOUND)
    target_link_libraries(loom PRIVATE Vulkan::Vulkan)
endif()

add_library(loom_import STATIC
    resource/GltfImporter.cpp
    resource/ImageImporter.cpp
    resource/KtxImporter.cpp
    resource/ObjImporter.cpp
)
add_library(loom::import ALIAS loom_import)
target_link_libraries(loom_import PUBLIC loom::loom)
target_link_libraries(
    loom_import PRIVATE
    loom::tinygltf
    loom::stb_image
    loom::ktx
    loom::tinyobjloader
)

if(LOOM_BUILD_INPUT)
    add_library(loom_input INTERFACE)
    add_library(loom::input ALIAS loom_input)
    target_link_libraries(loom_input INTERFACE loom::loom)
endif()

if(LOOM_BUILD_ANIM)
    add_library(loom_anim INTERFACE)
    add_library(loom::anim ALIAS loom_anim)
    target_link_libraries(loom_anim INTERFACE loom::loom)
endif()

if(LOOM_BUILD_SCENE)
    add_library(loom_scene INTERFACE)
    add_library(loom::scene ALIAS loom_scene)
    target_link_libraries(loom_scene INTERFACE loom::loom loom::entt)
endif()

if(LOOM_BUILD_TEXT)
    add_library(loom_text INTERFACE)
    add_library(loom::text ALIAS loom_text)
    target_link_libraries(loom_text INTERFACE loom::loom loom::freetype)
endif()

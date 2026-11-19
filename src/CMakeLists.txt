set(LOOM_LIBRARY_TYPE STATIC)
if(LOOM_BUILD_SHARED_LIBS)
    set(LOOM_LIBRARY_TYPE SHARED)
endif()

add_library(loom ${LOOM_LIBRARY_TYPE}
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
    graph/GraphDiagnostics.cpp
    graph/GraphValidator.cpp
    graph/PassExecutor.cpp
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
        device/RendererResourceService.cpp
        device/TextureService.cpp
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
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_compile_features(loom PUBLIC cxx_std_20)
target_include_directories(
    loom PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
    $<INSTALL_INTERFACE:include>
)
target_include_directories(loom PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/private
)
find_package(Threads REQUIRED)
target_link_libraries(loom PUBLIC loom::glm Threads::Threads)
target_link_libraries(loom PRIVATE loom::glfw)
if(LOOM_VULKAN_FOUND)
    target_link_libraries(loom PRIVATE Vulkan::Vulkan)
endif()

add_library(loom_import ${LOOM_LIBRARY_TYPE}
    resource/GltfImporter.cpp
    resource/ImageImporter.cpp
    resource/KtxImporter.cpp
    resource/ObjImporter.cpp
)
add_library(loom::import ALIAS loom_import)
set_target_properties(
    loom_import PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)
target_link_libraries(loom_import PUBLIC loom::loom)
target_link_libraries(
    loom_import PRIVATE
    loom::tinygltf
    loom::stb_image
    loom::ktx
    loom::tinyobjloader
)

if(LOOM_BUILD_INPUT)
    add_library(loom_input ${LOOM_LIBRARY_TYPE}
        ext/input/Input.cpp
        ext/input/InputSnapshot.cpp
        ext/input/ActionEvaluator.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_input PRIVATE LOOM_INPUT_EXPORTS)
    endif()
    set_target_properties(loom_input PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_input PUBLIC loom::loom)
    add_library(loom::input ALIAS loom_input)
endif()

if(LOOM_BUILD_ANIM)
    add_library(loom_anim ${LOOM_LIBRARY_TYPE} ext/anim/Anim.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_anim PRIVATE LOOM_ANIM_EXPORTS)
    endif()
    set_target_properties(loom_anim PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_anim PUBLIC loom::loom)
    add_library(loom::anim ALIAS loom_anim)
endif()

if(LOOM_BUILD_SCENE)
    add_library(loom_scene ${LOOM_LIBRARY_TYPE} ext/scene/Scene.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_scene PRIVATE LOOM_SCENE_EXPORTS)
    endif()
    set_target_properties(loom_scene PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_scene PUBLIC loom::loom loom::entt)
    add_library(loom::scene ALIAS loom_scene)
endif()

if(LOOM_BUILD_TEXT)
    add_library(loom_text ${LOOM_LIBRARY_TYPE}
        ext/text/Text.cpp
        ext/text/TextLayout.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_text PRIVATE LOOM_TEXT_EXPORTS)
    endif()
    set_target_properties(loom_text PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_text PUBLIC loom::loom loom::freetype)
    add_library(loom::text ALIAS loom_text)
endif()

if(LOOM_BUILD_EFFEX)
    add_library(loom_effex ${LOOM_LIBRARY_TYPE} ext/effex/Effex.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_effex PRIVATE LOOM_EFFEX_EXPORTS)
    endif()
    set_target_properties(loom_effex PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_effex PUBLIC loom::loom)
    add_library(loom::effex ALIAS loom_effex)
endif()

if(LOOM_BUILD_WORLD)
    add_library(loom_world ${LOOM_LIBRARY_TYPE} ext/world/World.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_world PRIVATE LOOM_WORLD_EXPORTS)
    endif()
    set_target_properties(loom_world PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_world PUBLIC loom::loom loom::scene)
    add_library(loom::world ALIAS loom_world)
endif()

if(LOOM_BUILD_MANIPULATOR)
    add_library(loom_manipulator ${LOOM_LIBRARY_TYPE}
        ext/manipulator/Manipulator.cpp
        ext/manipulator/HitTester.cpp
        ext/manipulator/DragController.cpp)
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_manipulator
            PRIVATE LOOM_MANIPULATOR_EXPORTS)
    endif()
    set_target_properties(loom_manipulator PROPERTIES
        POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(loom_manipulator PUBLIC
        loom::loom loom::input loom::scene)
    add_library(loom::manipulator ALIAS loom_manipulator)
endif()

if(LOOM_BUILD_UI AND NOT LOOM_BUILD_TEXT)
    message(STATUS "Loom: loom_ui requires LOOM_BUILD_TEXT; skipping UI")
endif()

if(LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    add_library(loom_ui ${LOOM_LIBRARY_TYPE}
        ext/ui/UiInput.cpp
        ext/ui/UiRenderTarget.cpp
        ext/ui/UiResourceRegistry.cpp
        ext/ui/UiText.cpp
        ext/ui/layout/UIBox.cpp
        ext/ui/layout/UIDock.cpp
        ext/ui/layout/UIGridLayout.cpp
        ext/ui/layout/UILayout.cpp
        ext/ui/layout/UIRelativeLayout.cpp
        ext/ui/layout/UIStackLayout.cpp
        ext/ui/style/Background.cpp
        ext/ui/style/UiTheme.cpp
        ext/ui/style/UIButtonStyle.cpp
        ext/ui/style/UICheckBoxStyle.cpp
        ext/ui/style/UILineEditStyle.cpp
        ext/ui/style/UILineStyle.cpp
        ext/ui/style/UIPanelStyle.cpp
        ext/ui/style/UIPictureStyle.cpp
        ext/ui/style/UIProgressBarStyle.cpp
        ext/ui/style/UIRadioButtonStyle.cpp
        ext/ui/style/UIScrollBarStyle.cpp
        ext/ui/style/UISliderStyle.cpp
        ext/ui/style/UIWidgetStyle.cpp
        ext/ui/widgets/UICheckBox.cpp
        ext/ui/widgets/UIComboBox.cpp
        ext/ui/widgets/UIContextMenu.cpp
        ext/ui/widgets/UIImageButton.cpp
        ext/ui/widgets/UILabel.cpp
        ext/ui/widgets/UILineEdit.cpp
        ext/ui/widgets/UILine.cpp
        ext/ui/widgets/UIManager.cpp
        ext/ui/widgets/UIPanel.cpp
        ext/ui/widgets/UIProgressBar.cpp
        ext/ui/widgets/UIRadioButton.cpp
        ext/ui/widgets/UIRadioGroup.cpp
        ext/ui/widgets/UIScrollBar.cpp
        ext/ui/widgets/UIScrollableContainer.cpp
        ext/ui/widgets/UIListWidget.cpp
        ext/ui/widgets/UISegmentedControl.cpp
        ext/ui/widgets/UIRichLabel.cpp
        ext/ui/widgets/UISlider.cpp
        ext/ui/widgets/UITableWidget.cpp
        ext/ui/widgets/UITabWidget.cpp
        ext/ui/widgets/UITreeWidget.cpp
        ext/ui/widgets/UISpacer.cpp
        ext/ui/widgets/UITextButton.cpp
        ext/ui/widgets/UIToast.cpp
        ext/ui/widgets/UIPicture.cpp
        ext/ui/widgets/UIWidget.cpp
    )
    loom_compile_shaders(
        loom_ui LOOM_UI_SHADER_DIR
        ext/ui/shaders/ui.vert
        ext/ui/shaders/ui.frag
    )
    if(LOOM_BUILD_SHARED_LIBS)
        target_compile_definitions(loom_ui PRIVATE LOOM_UI_EXPORTS)
    endif()
    set_target_properties(loom_ui PROPERTIES
        POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(loom_ui PUBLIC loom::loom loom::text loom::tinyxml2)
    add_library(loom::ui ALIAS loom_ui)
endif()

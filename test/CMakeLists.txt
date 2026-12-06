include(GoogleTest)

# Test executables live next to the DLLs in output/<Config>. Allow slower CI
# machines to start the process during post-build discovery.


add_executable(abi_contract abi/AbiContract.cpp)
target_link_libraries(abi_contract PRIVATE loom::loom)
add_test(NAME abi_contract_layout COMMAND abi_contract)
set_tests_properties(abi_contract_layout PROPERTIES LABELS "policy;cpu")

add_executable(abi_consumer abi/AbiConsumer.cpp)
target_link_libraries(abi_consumer PRIVATE loom::loom)
add_test(NAME abi_consumer_smoke COMMAND abi_consumer)
set_tests_properties(abi_consumer_smoke PROPERTIES LABELS "policy;cpu")

if(MSVC)
    set(LOOM_ABI_ARCH "${CMAKE_GENERATOR_PLATFORM}")
    if(NOT LOOM_ABI_ARCH)
        set(LOOM_ABI_ARCH "x64")
    endif()
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/abi_toolchain.txt"
        "compiler_id=${CMAKE_CXX_COMPILER_ID}\n"
        "compiler_version=${CMAKE_CXX_COMPILER_VERSION}\n"
        "msvc_version=${MSVC_VERSION}\n"
        "architecture=${LOOM_ABI_ARCH}\n"
        "cxx_standard=20\n"
        "generator=${CMAKE_GENERATOR}\n"
        "runtime=dynamic\n")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        add_test(
            NAME abi_toolchain_matrix
            COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/abi_check/check_toolchain.py
                --actual ${CMAKE_CURRENT_BINARY_DIR}/abi_toolchain.txt
                --baseline
                    ${CMAKE_CURRENT_SOURCE_DIR}/abi/toolchain_baseline.txt)
        set_tests_properties(
            abi_toolchain_matrix PROPERTIES LABELS "policy;cpu")
    endif()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(WIN32 AND MSVC AND Python3_FOUND)
    get_filename_component(LOOM_DUMPBIN_DIR "${CMAKE_LINKER}" DIRECTORY)
    find_program(LOOM_DUMPBIN dumpbin HINTS "${LOOM_DUMPBIN_DIR}")
    if(LOOM_DUMPBIN)
        set(LOOM_ABI_LIBRARIES
            loom loom-geometry loom-text loom-input loom-animation
            loom-scene loom-effex loom-manipulator loom-importer)
        foreach(abi_library IN LISTS LOOM_ABI_LIBRARIES)
            if(TARGET ${abi_library})
                if(abi_library STREQUAL "loom")
                    set(abi_test abi_exports)
                else()
                    set(abi_test "abi_exports_${abi_library}")
                endif()
                add_test(
                    NAME ${abi_test}
                    COMMAND ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/tools/abi_check/check_exports.py
                        --dumpbin ${LOOM_DUMPBIN}
                        --dll $<TARGET_FILE:${abi_library}>
                        --baseline
                            ${CMAKE_CURRENT_SOURCE_DIR}/abi/loom_exports.json
                        --library ${abi_library}
                        --config $<CONFIG>)
                set_tests_properties(
                    ${abi_test} PROPERTIES LABELS "policy;cpu")
            endif()
        endforeach()

        add_test(
            NAME abi_symbol_regression
            COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/abi_check/check_symbol_regression.py
                --dumpbin ${LOOM_DUMPBIN}
                --dll $<TARGET_FILE:loom>
                --required
                    ${CMAKE_CURRENT_SOURCE_DIR}/abi/required_symbols_loom.txt)
        set_tests_properties(
            abi_symbol_regression PROPERTIES LABELS "policy;cpu")
    endif()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    add_test(
        NAME sample_geometry_policy
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/tools/sample_geometry_check/check.py
            --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(sample_geometry_policy PROPERTIES LABELS "policy;cpu")
endif()

# Startup-time benchmark. Report-only by default (absolute timings are
# machine-dependent); pass --baseline to run_benchmark.py for a regression gate.
# Needs a GPU (headless device margin), no display. Run explicitly with
# `ctest -L benchmark`.
if(Python3_FOUND AND TARGET headless_offscreen)
    add_test(
        NAME benchmark_startup
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/tools/benchmark/run_benchmark.py
            --sample $<TARGET_FILE:headless_offscreen>
            --runs 3
            --frames 1
            --size 64
            --output ${CMAKE_CURRENT_BINARY_DIR}/benchmark_startup.ppm)
    set_tests_properties(benchmark_startup PROPERTIES LABELS "benchmark")
endif()

if(NOT LOOM_BUILD_GEOMETRY)
    message(FATAL_ERROR "LOOM_BUILD_TESTS requires LOOM_BUILD_GEOMETRY")
endif()

# Contract tests may inspect internal headers; keep them out of the public
# include tree.
include_directories(${CMAKE_SOURCE_DIR}/loom/loom/src/private)

# Core loom tests are consolidated into one executable. Pass `--unit <name>`
# to run a single test unit, or `--list-units` to list available units.
set(LOOM_CORE_TEST_SOURCES
    contract/AllocatorPolicyContract.cpp
    contract/BackendPolicyContract.cpp
    contract/CommandPoolPolicyContract.cpp
    contract/CullPolicyContract.cpp
    contract/DataContract.cpp
    contract/LifetimePolicyContract.cpp
    contract/PresentPolicyContract.cpp
    contract/ProfileContract.cpp
    contract/RenderContract.cpp
    contract/RenderGraphContract.cpp
    contract/ResourceContract.cpp
    contract/SubmitPolicyContract.cpp
    contract/SyncPolicyContract.cpp
    contract/WindowContract.cpp
)

if(LOOM_VULKAN_FOUND)
    list(APPEND LOOM_CORE_TEST_SOURCES contract/RendererContract.cpp)
endif()

add_executable(loom_core_tests core_main.cpp ${LOOM_CORE_TEST_SOURCES})
target_link_libraries(
    loom_core_tests PRIVATE loom::loom loom::geometry loom::importer loom::glfw
    GTest::gtest)
if(LOOM_VULKAN_FOUND)
    target_link_libraries(loom_core_tests PRIVATE Vulkan::Vulkan)
endif()
target_compile_definitions(
    loom_core_tests PRIVATE
    LOOM_TEST_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    LOOM_TEST_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")

# Window and Renderer tests require a display/Vulkan device. Keep them
# discoverable as individual ctest entries but label them so headless CI can
# skip them with `ctest -LE requires_display`.
set(LOOM_DISPLAY_RENDERER_TESTS
    "Renderer.PresentPolicyResolveModeSelectsSwapchainMode"
    "Renderer.CompileFailureSkipsPresentAndRecovers"
    "Renderer.RecoversFromInjectedFrameFailures")
string(REPLACE ";" ":" LOOM_DISPLAY_RENDERER_FILTER
       "${LOOM_DISPLAY_RENDERER_TESTS}")
string(REPLACE ";" ":" LOOM_DISPLAY_RENDERER_EXCLUDE
       "${LOOM_DISPLAY_RENDERER_TESTS}")

gtest_discover_tests(loom_core_tests
    DISCOVERY_TIMEOUT 120
    TEST_LIST core_tests_nodisplay
    TEST_FILTER "-Window.*:${LOOM_DISPLAY_RENDERER_EXCLUDE}"
    PROPERTIES LABELS "core;cpu")
gtest_discover_tests(loom_core_tests
    DISCOVERY_TIMEOUT 120
    TEST_LIST core_tests_window
    TEST_FILTER "Window.*"
    PROPERTIES LABELS "core;requires_display")
if(LOOM_VULKAN_FOUND)
    gtest_discover_tests(loom_core_tests
    DISCOVERY_TIMEOUT 120
        TEST_LIST core_tests_renderer
        TEST_FILTER "${LOOM_DISPLAY_RENDERER_FILTER}"
        PROPERTIES LABELS "core;requires_display")
    add_test(NAME renderer_contract_legacy COMMAND loom_core_tests --unit Renderer)
    set_tests_properties(
        renderer_contract_legacy
        PROPERTIES
        ENVIRONMENT "LOOM_FORCE_LEGACY_RENDER_PASS=1"
        LABELS "legacy;requires_display;core")
endif()

if(LOOM_BUILD_MANIPULATOR)
    add_executable(manipulator_contract contract/ManipulatorContract.cpp)
    target_link_libraries(
        manipulator_contract PRIVATE loom::manipulator loom::gtest)
    gtest_discover_tests(manipulator_contract
    DISCOVERY_TIMEOUT 120
                         PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_WORLD)
    add_executable(world_contract contract/WorldContract.cpp)
    target_link_libraries(world_contract PRIVATE loom::world loom::gtest)
    gtest_discover_tests(world_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_EFFEX)
    add_executable(effex_contract contract/EffexContract.cpp)
    target_link_libraries(effex_contract PRIVATE loom::effex loom::gtest)
    if(LOOM_VULKAN_FOUND)
        target_compile_definitions(effex_contract PRIVATE LOOM_TEST_HAS_VULKAN=1)
        loom_compile_shaders(
            effex_contract LOOM_TEST_PARTICLE_SHADER_DIR
            ../samples/particle_demo/shaders/particle.vert
            ../samples/particle_demo/shaders/particle.frag)
    endif()
    gtest_discover_tests(effex_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_TEXT)
    add_executable(text_contract contract/TextContract.cpp)
    target_link_libraries(text_contract PRIVATE loom::text loom::gtest)
    target_compile_definitions(
        text_contract PRIVATE
        LOOM_TEST_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf")
    if(LOOM_VULKAN_FOUND)
        target_compile_definitions(text_contract PRIVATE LOOM_TEST_HAS_VULKAN=1)
        loom_compile_shaders(
            text_contract LOOM_TEST_TEXT_SHADER_DIR
            ../samples/common/shaders/text.vert
            ../samples/common/shaders/text.frag)
    endif()
    gtest_discover_tests(text_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_SAMPLES)
    add_executable(screenshot_contract contract/ScreenshotContract.cpp)
    target_link_libraries(screenshot_contract PRIVATE loom::loom loom_samples_common loom::gtest)
    target_include_directories(screenshot_contract PRIVATE
        ${CMAKE_SOURCE_DIR}/samples/common)
    gtest_discover_tests(screenshot_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_SCENE)
    add_executable(scene_contract contract/SceneContract.cpp)
    target_link_libraries(scene_contract PRIVATE loom::scene loom::gtest)
    gtest_discover_tests(scene_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    add_executable(ui_contract contract/UiContract.cpp)
    target_link_libraries(ui_contract PRIVATE loom::ui loom::gtest)
    target_compile_definitions(
        ui_contract PRIVATE
        LOOM_UI_TEST_FONT_DIR="${CMAKE_SOURCE_DIR}/data/fonts")
    gtest_discover_tests(ui_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
    add_test(NAME ui_contract_legacy COMMAND ui_contract)
    set_tests_properties(
        ui_contract_legacy
        PROPERTIES
        ENVIRONMENT "LOOM_FORCE_LEGACY_RENDER_PASS=1"
        LABELS "legacy;requires_display")
endif()

if(LOOM_BUILD_INPUT AND LOOM_BUILD_ANIM AND LOOM_BUILD_SCENE)
    add_executable(library_contract contract/LibraryContract.cpp)
    target_link_libraries(
        library_contract PRIVATE
        loom::input loom::animation loom::scene loom::gtest
    )
    gtest_discover_tests(library_contract
    DISCOVERY_TIMEOUT 120 PROPERTIES LABELS "cpu")
endif()

if(LOOM_VULKAN_FOUND AND LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    # One executable for all loom-ui golden scenes; dispatch with --scene.
    add_executable(
        ui_golden
        golden/UiGolden.cpp
        golden/UiGoldenMain.cpp
        golden/UiButtonGolden.cpp
        golden/UiLabelGolden.cpp
        golden/UiImageButtonGolden.cpp
        golden/UiToggleGolden.cpp
        golden/UiLineEditGolden.cpp
        golden/UiSliderProgressGolden.cpp
        golden/UiCollectionsGolden.cpp
        golden/UiPanelWidgetsGolden.cpp
        golden/UiThemeGolden.cpp
        golden/UiExtrasGolden.cpp
    )
    target_link_libraries(
        ui_golden PRIVATE loom::ui loom::text loom::loom loom::importer loom::cli11)
    target_compile_definitions(
        ui_golden PRIVATE
        LOOM_UI_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_BUTTON_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_BUTTON_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_LABEL_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_LABEL_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_IMAGE_BUTTON_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_IMAGE_BUTTON_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_TOGGLE_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_TOGGLE_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_LINE_EDIT_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_LINE_EDIT_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_SLIDER_PROGRESS_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_SLIDER_PROGRESS_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_COLLECTIONS_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_COLLECTIONS_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_PANEL_WIDGETS_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_PANEL_WIDGETS_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_THEME_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_THEME_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
        LOOM_UI_THEME_GOLDEN_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
        LOOM_UI_EXTRAS_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
        LOOM_UI_EXTRAS_GOLDEN_FONT_PATH="${CMAKE_SOURCE_DIR}/data/fonts/arial.ttf"
    )

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        set(ui_scenes primitives button label image_button toggle line_edit slider_progress collections panel_widgets theme segment toast pictures rich layout stress)
        foreach(scene IN LISTS ui_scenes)
            set(reference "ui_${scene}.ppm")
            set(golden_size 128)
            set(test_name "golden_ui_${scene}")
            if(scene STREQUAL "primitives")
                set(reference "ui_golden.ppm")
                set(golden_size 64)
                set(test_name "golden_ui_golden")
            elseif(scene STREQUAL "collections")
                set(golden_size 160)
            elseif(scene STREQUAL "panel_widgets")
                set(golden_size 200)
            elseif(scene STREQUAL "theme")
                set(golden_size 200)
            elseif(scene STREQUAL "stress")
                set(golden_size 200)
            elseif(scene STREQUAL "segment" OR scene STREQUAL "toast"
                   OR scene STREQUAL "pictures" OR scene STREQUAL "rich"
                   OR scene STREQUAL "layout")
                set(golden_size 160)
            endif()
            add_test(
                NAME ${test_name}
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/golden_image/run_golden.py
                    --sample $<TARGET_FILE:ui_golden>
                    --reference
                        ${CMAKE_CURRENT_SOURCE_DIR}/assets/golden/${reference}
                    --actual
                        ${CMAKE_CURRENT_BINARY_DIR}/golden/${reference}
                    --size ${golden_size}
                    --sample-args "--scene ${scene}"
            )
            set_tests_properties(
                ${test_name}
                PROPERTIES LABELS "golden;ui"
            )
        endforeach()
    endif()
endif()

if(LOOM_VULKAN_FOUND AND LOOM_BUILD_EFFEX)
    add_executable(merged_scene_golden golden/MergedSceneGolden.cpp)
    target_link_libraries(
        merged_scene_golden PRIVATE
        loom::loom loom::importer loom::effex loom::geometry loom::cli11)
    target_include_directories(
        merged_scene_golden PRIVATE ${CMAKE_SOURCE_DIR}/samples)
    target_compile_definitions(
        merged_scene_golden PRIVATE
        LOOM_MERGED_GOLDEN_MODEL_ASSET="${CMAKE_SOURCE_DIR}/samples/model_viewer/assets/dragon.obj"
    )
    loom_compile_shaders(
        merged_scene_golden LOOM_MERGED_GOLDEN_POSTFX_SHADER_DIR
        ../samples/postfx_gallery/shaders/scene.vert
        ../samples/postfx_gallery/shaders/scene.frag
        ../samples/postfx_gallery/shaders/bloom_scene.vert
        ../samples/postfx_gallery/shaders/bloom_scene.frag
    )
    loom_compile_shaders(
        merged_scene_golden LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR
        ../samples/model_viewer/shaders/lit.frag
    )
    loom_compile_shader_as(
        merged_scene_golden LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR
        ../samples/common/shaders/model_world.vert lit.vert)
    loom_compile_shaders(
        merged_scene_golden LOOM_MERGED_GOLDEN_PBR_SHADER_DIR
        ../samples/pbr_demo/shaders/pbr_direct.frag
    )
    loom_compile_shader_as(
        merged_scene_golden LOOM_MERGED_GOLDEN_PBR_SHADER_DIR
        ../samples/common/shaders/model_world.vert pbr.vert)
    loom_compile_shaders(
        merged_scene_golden LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR
        ../samples/reflection_demo/shaders/planar_scene.frag
        ../samples/reflection_demo/shaders/planar_ground.vert
        ../samples/reflection_demo/shaders/planar_ground.frag
    )
    loom_compile_shader_as(
        merged_scene_golden LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR
        ../samples/common/shaders/model_lit.vert planar_scene.vert)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        foreach(scene IN ITEMS postfx model pbr reflection)
            add_test(
                NAME golden_merged_scene_${scene}
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/golden_image/run_golden.py
                    --sample $<TARGET_FILE:merged_scene_golden>
                    --reference
                        ${CMAKE_CURRENT_SOURCE_DIR}/assets/golden/merged_scene_${scene}.ppm
                    --actual
                        ${CMAKE_CURRENT_BINARY_DIR}/golden/merged_scene_${scene}.ppm
                    --size 64
                    --tolerance 16
                    --max-diff-ratio 0.05
                    --sample-args "--scene ${scene}"
            )
            set_tests_properties(
                golden_merged_scene_${scene}
                PROPERTIES LABELS "golden;samples"
            )
        endforeach()
    endif()
endif()

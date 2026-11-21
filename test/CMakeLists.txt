include(GoogleTest)

# Contract tests may inspect internal headers; keep them out of the public
# include tree.
include_directories(${CMAKE_SOURCE_DIR}/loom/src/private)

add_executable(window_contract contract/WindowContract.cpp)
target_link_libraries(window_contract PRIVATE loom::loom loom::glfw loom::gtest)
# Requires a windowing session; skip with `ctest -LE requires_display`.
gtest_discover_tests(window_contract PROPERTIES LABELS "requires_display")

if(LOOM_BUILD_MANIPULATOR)
    add_executable(manipulator_contract contract/ManipulatorContract.cpp)
    target_link_libraries(
        manipulator_contract PRIVATE loom::manipulator loom::gtest)
    gtest_discover_tests(manipulator_contract)
endif()

if(LOOM_BUILD_WORLD)
    add_executable(world_contract contract/WorldContract.cpp)
    target_link_libraries(world_contract PRIVATE loom::world loom::gtest)
    gtest_discover_tests(world_contract)
endif()

if(LOOM_BUILD_EFFEX)
    add_executable(effex_contract contract/EffexContract.cpp)
    target_link_libraries(effex_contract PRIVATE loom::effex loom::gtest)
    gtest_discover_tests(effex_contract)
endif()

if(LOOM_BUILD_TEXT)
    add_executable(text_contract contract/TextContract.cpp)
    target_link_libraries(text_contract PRIVATE loom::text loom::gtest)
    gtest_discover_tests(text_contract)
endif()

if(LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    add_executable(ui_contract contract/UiContract.cpp)
    target_link_libraries(ui_contract PRIVATE loom::ui loom::gtest)
    target_compile_definitions(
        ui_contract PRIVATE
        LOOM_UI_TEST_FONT_DIR="${CMAKE_SOURCE_DIR}/data/fonts")
    gtest_discover_tests(ui_contract)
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
    gtest_discover_tests(library_contract)
endif()

add_executable(data_contract contract/DataContract.cpp)
target_link_libraries(data_contract PRIVATE loom::loom loom::importer loom::gtest)
target_compile_definitions(
    data_contract PRIVATE
    LOOM_TEST_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
gtest_discover_tests(data_contract)

add_executable(resource_contract contract/ResourceContract.cpp)
target_link_libraries(resource_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(resource_contract)

add_executable(sync_policy_contract contract/SyncPolicyContract.cpp)
target_link_libraries(sync_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(sync_policy_contract)

add_executable(lifetime_policy_contract contract/LifetimePolicyContract.cpp)
target_link_libraries(lifetime_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(lifetime_policy_contract)

add_executable(render_contract contract/RenderContract.cpp)
target_link_libraries(render_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(render_contract)

add_executable(cull_policy_contract contract/CullPolicyContract.cpp)
target_link_libraries(cull_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(cull_policy_contract)

add_executable(submit_policy_contract contract/SubmitPolicyContract.cpp)
target_link_libraries(submit_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(submit_policy_contract)

add_executable(backend_policy_contract contract/BackendPolicyContract.cpp)
target_link_libraries(backend_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(backend_policy_contract)

add_executable(allocator_policy_contract contract/AllocatorPolicyContract.cpp)
target_link_libraries(allocator_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(allocator_policy_contract)

add_executable(command_pool_policy_contract contract/CommandPoolPolicyContract.cpp)
target_link_libraries(command_pool_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(command_pool_policy_contract)

add_executable(present_policy_contract contract/PresentPolicyContract.cpp)
target_link_libraries(present_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(present_policy_contract)

add_executable(profile_contract contract/ProfileContract.cpp)
target_link_libraries(profile_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(profile_contract)

add_executable(render_graph_contract contract/RenderGraphContract.cpp)
target_link_libraries(render_graph_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(render_graph_contract)

if(LOOM_VULKAN_FOUND)
    add_executable(renderer_contract contract/RendererContract.cpp)
    target_link_libraries(renderer_contract PRIVATE loom::loom Vulkan::Vulkan loom::gtest)
    target_compile_definitions(
        renderer_contract PRIVATE
        LOOM_TEST_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders"
    )
    # Requires a windowing session and a Vulkan device; skip with
    # `ctest -LE requires_display`.
    gtest_discover_tests(renderer_contract PROPERTIES LABELS "requires_display")
    add_test(NAME renderer_contract_legacy COMMAND renderer_contract)
    set_tests_properties(
        renderer_contract_legacy
        PROPERTIES
        ENVIRONMENT "LOOM_FORCE_LEGACY_RENDER_PASS=1"
        LABELS "legacy;requires_display")
endif()

if(LOOM_VULKAN_FOUND AND LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    add_executable(ui_golden golden/UiGolden.cpp)
    target_link_libraries(ui_golden PRIVATE loom::ui loom::loom loom::cli11)
    target_compile_definitions(
        ui_golden PRIVATE
        LOOM_UI_GOLDEN_SHADER_DIR="${CMAKE_BINARY_DIR}/loom-ui/shaders/loom-ui"
    )

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        add_test(
            NAME golden_ui_golden
            COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/tools/golden_image/run_golden.py
                --sample $<TARGET_FILE:ui_golden>
                --reference
                    ${CMAKE_CURRENT_SOURCE_DIR}/assets/golden/ui_golden.ppm
                --actual
                    ${CMAKE_CURRENT_BINARY_DIR}/golden/ui_golden.ppm
                --size 64
        )
        set_tests_properties(
            golden_ui_golden
            PROPERTIES LABELS "golden;ui"
        )
    endif()
endif()

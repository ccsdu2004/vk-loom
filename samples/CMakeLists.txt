add_executable(loom_glfw_window glfw_window/Main.cpp)
target_link_libraries(loom_glfw_window PRIVATE loom::glfw)

add_executable(loom_window loom_window/Main.cpp)
target_link_libraries(loom_window PRIVATE loom::loom)

if(LOOM_VULKAN_FOUND)
    add_executable(hello_loom hello_loom/Main.cpp)
    target_link_libraries(hello_loom PRIVATE loom::loom)
    target_compile_definitions(
        hello_loom PRIVATE
        LOOM_HELLO_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/hello_loom/shaders"
    )
endif()

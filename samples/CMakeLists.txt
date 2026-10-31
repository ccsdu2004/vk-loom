add_executable(loom_glfw_window glfw_window/Main.cpp)
target_link_libraries(loom_glfw_window PRIVATE loom::glfw)

add_executable(loom_window loom_window/Main.cpp)
target_link_libraries(loom_window PRIVATE loom::loom)

add_library(loom STATIC
    platform/WindowGlfw.cpp
    Camera.cpp
    resource/BoundingBox.cpp
    resource/MeshData.cpp
    resource/BuiltinMeshes.cpp
)
add_library(loom::loom ALIAS loom)

target_compile_features(loom PUBLIC cxx_std_20)
target_include_directories(
    loom PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom PUBLIC loom::third_party)

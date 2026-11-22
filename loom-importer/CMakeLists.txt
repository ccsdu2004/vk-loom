add_library(loom-importer ${LOOM_LIBRARY_TYPE}
    src/GltfImporter.cpp
    src/ImageImporter.cpp
    src/ImportDispatcher.cpp
    src/KtxImporter.cpp
    src/ObjImporter.cpp
)
add_library(loom::importer ALIAS loom-importer)
set_target_properties(
    loom-importer PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)
target_include_directories(
    loom-importer PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-importer PUBLIC loom::loom)
target_link_libraries(
    loom-importer PRIVATE
    loom::tinygltf
    loom::stb_image
    loom::ktx
    loom::tinyobjloader
)

add_library(loom-importer ${LOOM_LIBRARY_TYPE}
    src/ImageImporter.cpp
    src/ImportDispatcher.cpp
    src/KtxImporter.cpp
    src/ObjImporter.cpp
    src/import/GltfAccessor.cpp
    src/import/GltfImporter.cpp
    src/import/GltfLoader.cpp
    src/import/GltfMaterialDecoder.cpp
    src/import/GltfMeshBuilder.cpp
    src/import/GltfSceneImporter.cpp
    src/import/GltfSkinnedImporter.cpp
)
add_library(loom::importer ALIAS loom-importer)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-importer PRIVATE LOOM_IMPORTER_EXPORTS)
endif()
set_target_properties(
    loom-importer PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    EXPORT_NAME importer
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

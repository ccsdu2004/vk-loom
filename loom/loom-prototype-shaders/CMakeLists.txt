# Optional prototype convenience layer (experimental, not part of the published
# library surface). It wraps the explicit core API and the importer.
add_library(loom-prototype-shaders ${LOOM_LIBRARY_TYPE}
    src/PrototypeHotReload.cpp
    src/PrototypePipelineBuilder.cpp
    src/PrototypeScene.cpp
)
add_library(loom::prototype ALIAS loom-prototype-shaders)

if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-prototype-shaders
        PRIVATE LOOM_PROTOTYPE_EXPORTS)
endif()

set_target_properties(loom-prototype-shaders PROPERTIES
    POSITION_INDEPENDENT_CODE ON)

target_include_directories(
    loom-prototype-shaders PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(loom-prototype-shaders PUBLIC loom::loom loom::importer)

# Compile the preset shaders and point the library at the build output via
# LOOM_PROTOTYPE_SHADER_DIR (same mechanism samples use).
loom_compile_shaders(loom-prototype-shaders LOOM_PROTOTYPE_SHADER_DIR
    shaders/solid_color.vert
    shaders/solid_color.frag
    shaders/textured.vert
    shaders/textured.frag
    shaders/simple_pbr.vert
    shaders/simple_pbr.frag
    shaders/fullscreen.vert
    shaders/fullscreen.frag
)

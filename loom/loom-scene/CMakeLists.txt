add_library(loom-scene ${LOOM_LIBRARY_TYPE} src/Scene.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-scene PRIVATE LOOM_SCENE_EXPORTS)
endif()
set_target_properties(loom-scene PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-scene PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-scene PUBLIC loom::loom loom::entt)
add_library(loom::scene ALIAS loom-scene)

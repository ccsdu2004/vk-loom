add_library(loom-world ${LOOM_LIBRARY_TYPE} src/World.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-world PRIVATE LOOM_WORLD_EXPORTS)
endif()
set_target_properties(loom-world PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-world PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-world PUBLIC loom::loom loom::scene)
add_library(loom::world ALIAS loom-world)

add_library(loom-geometry ${LOOM_LIBRARY_TYPE} src/Primitives.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-geometry PRIVATE LOOM_GEOMETRY_EXPORTS)
endif()
set_target_properties(loom-geometry PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON
    EXPORT_NAME geometry)
target_include_directories(
    loom-geometry PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-geometry PUBLIC loom::loom)
add_library(loom::geometry ALIAS loom-geometry)

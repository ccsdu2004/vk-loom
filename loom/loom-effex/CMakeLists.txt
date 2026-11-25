add_library(loom-effex ${LOOM_LIBRARY_TYPE} src/Effects.cpp src/Particles.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-effex PRIVATE LOOM_EFFEX_EXPORTS)
endif()
set_target_properties(loom-effex PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-effex PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-effex PUBLIC loom::loom)
add_library(loom::effex ALIAS loom-effex)

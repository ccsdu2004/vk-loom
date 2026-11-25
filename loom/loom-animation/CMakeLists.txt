add_library(loom-animation ${LOOM_LIBRARY_TYPE} src/Anim.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-animation PRIVATE LOOM_ANIM_EXPORTS)
endif()
set_target_properties(loom-animation PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-animation PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-animation PUBLIC loom::loom)
add_library(loom::animation ALIAS loom-animation)

add_library(loom-text ${LOOM_LIBRARY_TYPE}
    src/Text.cpp
    src/TextLayout.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-text PRIVATE LOOM_TEXT_EXPORTS)
endif()
set_target_properties(loom-text PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON
    EXPORT_NAME text)
target_include_directories(
    loom-text PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-text PUBLIC loom::loom)
if(LOOM_BUILD_SHARED_LIBS)
    target_link_libraries(loom-text PRIVATE loom::freetype)
else()
    target_link_libraries(loom-text PUBLIC loom::freetype)
endif()
add_library(loom::text ALIAS loom-text)

add_library(loom-input ${LOOM_LIBRARY_TYPE}
    src/Input.cpp
    src/InputSnapshot.cpp
    src/ActionEvaluator.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-input PRIVATE LOOM_INPUT_EXPORTS)
endif()
set_target_properties(loom-input PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-input PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-input PUBLIC loom::loom)
add_library(loom::input ALIAS loom-input)

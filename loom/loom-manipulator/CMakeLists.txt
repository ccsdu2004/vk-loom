add_library(loom-manipulator ${LOOM_LIBRARY_TYPE}
    src/Ray.cpp
    src/HitTester.cpp
    src/FlyController.cpp
    src/Dragger.cpp
    src/Draggers.cpp
    src/CameraManipulator.cpp
    src/DraggerRegistry.cpp
    src/GizmoGeometry.cpp
    src/GizmoRenderer.cpp)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-manipulator PRIVATE LOOM_MANIPULATOR_EXPORTS)
endif()
set_target_properties(loom-manipulator PROPERTIES
    POSITION_INDEPENDENT_CODE ON WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_include_directories(
    loom-manipulator PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-manipulator PUBLIC
    loom::loom loom::input loom::scene)
add_library(loom::manipulator ALIAS loom-manipulator)

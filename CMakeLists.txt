cmake_minimum_required(VERSION 3.20)

project(loom VERSION 0.6.0 LANGUAGES C CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(LOOM_FETCH_DEPS "Fetch VMA/GLFW with FetchContent when no local copy is found" OFF)
option(LOOM_VULKAN_VALIDATION "Enable the Vulkan validation layer in Debug builds" ON)
option(LOOM_GLFW_STATIC_RUNTIME "Link GLFW built with the static CRT (/MT)" OFF)
option(LOOM_BUILD_SAMPLES "Build sample programs" ON)
option(LOOM_BUILD_TESTS "Build contract tests" ON)
option(LOOM_BUILD_INPUT "Build loom-input helper library" ON)
option(LOOM_BUILD_ANIM "Build loom-animation helper library" ON)
option(LOOM_BUILD_GEOMETRY "Build loom-geometry helper library" ON)
option(LOOM_BUILD_SCENE "Build loom-scene helper library" ON)
option(LOOM_BUILD_TEXT "Build loom-text helper library" ON)
option(LOOM_BUILD_EFFEX "Build loom-effex helper library" ON)
option(LOOM_BUILD_WORLD "Build loom-world helper library" ON)
option(LOOM_BUILD_MANIPULATOR "Build loom-manipulator helper library" ON)
option(LOOM_BUILD_UI "Build loom-ui helper library" ON)
option(LOOM_BUILD_PROTOTYPE "Build loom-prototype-shaders convenience library" ON)
option(LOOM_BUILD_SHARED_LIBS "Build Loom libraries as shared libraries" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(LoomShaders)

if(LOOM_GLFW_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/output)

if(MSVC)
    # Sources are UTF-8; keep Chinese string literals and comments intact.
    add_compile_options(/utf-8)
endif()

find_package(Vulkan QUIET)

if(LOOM_BUILD_SHARED_LIBS)
    set(LOOM_LIBRARY_TYPE SHARED)
else()
    set(LOOM_LIBRARY_TYPE STATIC)
endif()

add_subdirectory(third_party)
add_subdirectory(loom/loom)
if(LOOM_BUILD_GEOMETRY)
    add_subdirectory(loom/loom-geometry)
endif()
add_subdirectory(loom/loom-importer)

if(LOOM_BUILD_INPUT)
    add_subdirectory(loom/loom-input)
endif()
if(LOOM_BUILD_ANIM)
    add_subdirectory(loom/loom-animation)
endif()
if(LOOM_BUILD_SCENE)
    add_subdirectory(loom/loom-scene)
endif()
if(LOOM_BUILD_TEXT)
    add_subdirectory(loom/loom-text)
endif()
if(LOOM_BUILD_EFFEX)
    add_subdirectory(loom/loom-effex)
endif()
if(LOOM_BUILD_WORLD)
    add_subdirectory(loom/loom-world)
endif()
if(LOOM_BUILD_MANIPULATOR)
    add_subdirectory(loom/loom-manipulator)
endif()
if(LOOM_BUILD_UI AND NOT LOOM_BUILD_TEXT)
    message(STATUS "Loom: loom-ui requires LOOM_BUILD_TEXT; skipping UI")
endif()
if(LOOM_BUILD_UI AND LOOM_BUILD_TEXT)
    add_subdirectory(loom/loom-ui)
endif()
if(LOOM_BUILD_PROTOTYPE)
    add_subdirectory(loom/loom-prototype-shaders)
endif()

if(LOOM_BUILD_SAMPLES OR LOOM_BUILD_TESTS)
    enable_testing()
endif()

if(LOOM_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()

if(LOOM_BUILD_TESTS)
    add_subdirectory(test)
endif()

# --- Install / export -------------------------------------------------------
install(
    TARGETS loom
    EXPORT LoomTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(TARGETS loom_glm EXPORT LoomTargets)

if(TARGET loom-geometry)
    install(
        TARGETS loom-geometry
        EXPORT LoomTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
endif()
if(TARGET loom-importer)
    install(
        TARGETS loom-importer
        EXPORT LoomTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
endif()
if(TARGET loom-text)
    install(
        TARGETS loom-text
        EXPORT LoomTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
endif()

install(DIRECTORY loom/loom/include/loom DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY loom/loom/include/loom_ext DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY third_party/glm DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(LOOM_BUILD_GEOMETRY)
    install(
        DIRECTORY loom/loom-geometry/include/loom_ext/geometry
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom_ext)
endif()
if(LOOM_BUILD_TEXT)
    install(
        DIRECTORY loom/loom-text/include/loom_ext/text
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom_ext)
endif()
install(
    FILES loom/loom-importer/include/loom/LoomImport.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom
)
install(
    FILES loom/loom-importer/include/loom/import/Import.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom/import
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/LoomConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/LoomConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/LoomConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/LoomConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/LoomConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom
)
install(
    EXPORT LoomTargets
    NAMESPACE loom::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom
)

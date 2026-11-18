cmake_minimum_required(VERSION 3.20)

project(loom VERSION 0.1.0 LANGUAGES C CXX)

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
option(LOOM_BUILD_INPUT "Build loom_input helper library" ON)
option(LOOM_BUILD_ANIM "Build loom_anim helper library" ON)
option(LOOM_BUILD_SCENE "Build loom_scene helper library" ON)
option(LOOM_BUILD_TEXT "Build loom_text helper library" ON)
option(LOOM_BUILD_EFFEX "Build loom_effex helper library" ON)
option(LOOM_BUILD_WORLD "Build loom_world helper library" ON)
option(LOOM_BUILD_MANIPULATOR "Build loom_manipulator helper library" ON)
option(LOOM_BUILD_UI "Build loom_ui helper library" ON)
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

add_subdirectory(third_party)
add_subdirectory(src)

if(LOOM_BUILD_SAMPLES OR LOOM_BUILD_TESTS)
    enable_testing()
endif()

if(LOOM_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()

if(LOOM_BUILD_TESTS)
    add_subdirectory(test)
endif()

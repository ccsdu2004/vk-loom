# Third-party dependency layer.
#
# Vendored libraries live in this directory. GLFW and VMA are resolved from
# the system first, then fetched with FetchContent when LOOM_FETCH_DEPS is ON.
# Vulkan is expected to come from the Vulkan SDK.

add_library(loom_third_party INTERFACE)
add_library(loom::third_party ALIAS loom_third_party)

# --- glm (vendored, header-only) -------------------------------------------
add_library(loom_glm INTERFACE)
add_library(loom::glm ALIAS loom_glm)
set_target_properties(loom_glm PROPERTIES EXPORT_NAME glm)
target_include_directories(
    loom_glm SYSTEM INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(loom_third_party INTERFACE loom_glm)

# --- stb_image (vendored) ---------------------------------------------------
add_library(loom_stb_image STATIC stb/stb_image.cpp)
add_library(loom::stb_image ALIAS loom_stb_image)
target_include_directories(
    loom_stb_image SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/stb"
)
target_link_libraries(loom_third_party INTERFACE loom_stb_image)

# --- CLI11 (vendored, header-only) -----------------------------------------
add_library(loom_cli11 INTERFACE)
add_library(loom::cli11 ALIAS loom_cli11)
target_include_directories(
    loom_cli11 SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/CLI11/include"
)
target_link_libraries(loom_third_party INTERFACE loom_cli11)

# --- EnTT (vendored, header-only, planned for loom_scene) -------------------
add_library(loom_entt INTERFACE)
add_library(loom::entt ALIAS loom_entt)
target_compile_features(loom_entt INTERFACE cxx_std_20)
target_include_directories(
    loom_entt SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/entt/src"
)

# --- tinygltf (vendored) ----------------------------------------------------
add_library(loom_tinygltf STATIC tinygltf/tiny_gltf_impl.cpp)
add_library(loom::tinygltf ALIAS loom_tinygltf)
target_include_directories(
    loom_tinygltf SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/tinygltf"
)
target_compile_definitions(
    loom_tinygltf PUBLIC
    TINYGLTF_NO_STB_IMAGE
    TINYGLTF_NO_STB_IMAGE_WRITE
    TINYGLTF_NO_EXTERNAL_IMAGE
)
target_link_libraries(loom_third_party INTERFACE loom_tinygltf)

# --- tinyxml2 (vendored, loom_ui theme files) --------------------------------
add_library(loom_tinyxml2 STATIC tinyxml2/tinyxml2.cpp)
add_library(loom::tinyxml2 ALIAS loom_tinyxml2)
target_include_directories(
    loom_tinyxml2 SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/tinyxml2"
)
target_link_libraries(loom_third_party INTERFACE loom_tinyxml2)
# --- FreeType (vendored) ----------------------------------------------------
# Only the core TTF/OTF path is needed for the text samples.
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HVF ON CACHE BOOL "" FORCE)
add_subdirectory(freetype EXCLUDE_FROM_ALL)
add_library(loom::freetype ALIAS freetype)
target_link_libraries(loom_third_party INTERFACE freetype)

# --- tinyobjloader (vendored) ----------------------------------------------
add_library(loom_tinyobjloader STATIC tinyobjloader/tiny_obj_loader.cc)
add_library(loom::tinyobjloader ALIAS loom_tinyobjloader)
target_include_directories(
    loom_tinyobjloader SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tinyobjloader"
)
target_link_libraries(loom_third_party INTERFACE loom_tinyobjloader)

# --- libktx (vendored reader subset) ---------------------------------------
add_subdirectory(ktx)
target_link_libraries(loom_third_party INTERFACE loom::ktx)

# --- GoogleTest (vendored, tests only) -------------------------------------
if(LOOM_BUILD_TESTS)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(googletest EXCLUDE_FROM_ALL)

    add_library(loom_gtest INTERFACE)
    add_library(loom::gtest ALIAS loom_gtest)
    target_link_libraries(loom_gtest INTERFACE GTest::gtest GTest::gtest_main)
    message(STATUS "Loom: using vendored GoogleTest 1.18.0")
endif()

# --- Vulkan -----------------------------------------------------------------
find_package(Vulkan QUIET)
if(Vulkan_FOUND)
    set(LOOM_VULKAN_FOUND TRUE PARENT_SCOPE)
    target_link_libraries(loom_third_party INTERFACE Vulkan::Vulkan)
    message(STATUS "Loom: using Vulkan from ${Vulkan_INCLUDE_DIRS}")
else()
    message(WARNING "Loom: Vulkan SDK not found; rendering targets cannot be built yet")
endif()

# --- GLFW -------------------------------------------------------------------
# Prefer the vendored GLFW 3.5.1 WIN64 static package, then a system package,
# then FetchContent. The vendored package is described in third_party/glfw.
add_library(loom_glfw INTERFACE)
add_library(loom::glfw ALIAS loom_glfw)
target_link_libraries(loom_third_party INTERFACE loom_glfw)

set(LOOM_GLFW_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/glfw")
set(LOOM_GLFW_VENDORED OFF)

if(WIN32 AND EXISTS "${LOOM_GLFW_ROOT}/include/GLFW/glfw3.h")
    if(MSVC)
        if(MSVC_VERSION GREATER_EQUAL 1950)
            set(_loom_glfw_dir "lib-vc2026")
        elseif(MSVC_VERSION GREATER_EQUAL 1930)
            set(_loom_glfw_dir "lib-vc2022")
        elseif(MSVC_VERSION GREATER_EQUAL 1920)
            set(_loom_glfw_dir "lib-vc2019")
        else()
            set(_loom_glfw_dir "lib-vc2017")
        endif()
        if(LOOM_GLFW_STATIC_RUNTIME)
            set(_loom_glfw_lib "${LOOM_GLFW_ROOT}/${_loom_glfw_dir}/glfw3_mt.lib")
            if(NOT EXISTS "${_loom_glfw_lib}")
                message(WARNING "Loom: ${_loom_glfw_dir}/glfw3_mt.lib is not vendored; falling back to glfw3.lib")
                set(_loom_glfw_lib "${LOOM_GLFW_ROOT}/${_loom_glfw_dir}/glfw3.lib")
            endif()
        else()
            set(_loom_glfw_lib "${LOOM_GLFW_ROOT}/${_loom_glfw_dir}/glfw3.lib")
        endif()
    elseif(MINGW)
        set(_loom_glfw_lib "${LOOM_GLFW_ROOT}/lib-mingw-w64/libglfw3.a")
    else()
        set(_loom_glfw_lib "")
    endif()
    if(_loom_glfw_lib AND EXISTS "${_loom_glfw_lib}")
        add_library(loom_glfw_prebuilt UNKNOWN IMPORTED)
        set_target_properties(
            loom_glfw_prebuilt PROPERTIES
            IMPORTED_LOCATION "${_loom_glfw_lib}"
            INTERFACE_INCLUDE_DIRECTORIES "${LOOM_GLFW_ROOT}/include"
        )
        if(MSVC)
            # The vendored GLFW binaries are release CRT builds. In Debug the
            # app uses the debug CRT, so ignore GLFW's release default library
            # to avoid LNK4098 while still resolving symbols from MSVCRTd.
            target_link_options(
                loom_glfw_prebuilt INTERFACE
                "$<$<CONFIG:Debug>:/NODEFAULTLIB:MSVCRT>"
            )
        endif()
        target_link_libraries(loom_glfw INTERFACE loom_glfw_prebuilt)
        if(WIN32)
            target_link_libraries(loom_glfw INTERFACE user32 gdi32 shell32 winmm)
        endif()
        set(LOOM_GLFW_VENDORED ON)
        message(STATUS "Loom: using vendored GLFW 3.5.1 (${_loom_glfw_lib})")
    endif()
endif()

if(NOT LOOM_GLFW_VENDORED)
    find_package(glfw3 3.3 CONFIG QUIET)
    if(TARGET glfw)
        target_link_libraries(loom_glfw INTERFACE glfw)
        message(STATUS "Loom: using system GLFW")
    elseif(LOOM_FETCH_DEPS)
        include(FetchContent)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG 3.4
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(glfw)
        target_link_libraries(loom_glfw INTERFACE glfw)
        message(STATUS "Loom: fetched GLFW 3.4")
    else()
        message(WARNING "Loom: GLFW not found and LOOM_FETCH_DEPS=OFF")
    endif()
endif()

# --- VulkanMemoryAllocator --------------------------------------------------
add_library(loom_vma INTERFACE)
add_library(loom::vma ALIAS loom_vma)

set(LOOM_VMA_FOUND FALSE)
find_path(
    LOOM_VMA_INCLUDE_DIR
    NAMES vk_mem_alloc.h
    HINTS
    "$ENV{VULKAN_SDK}/Include/vma"
    "$ENV{VULKAN_SDK}/include/vma"
    "$ENV{VULKAN_SDK}/Include"
    "${Vulkan_INCLUDE_DIRS}/vma"
    "${Vulkan_INCLUDE_DIRS}"
)
if(LOOM_VMA_INCLUDE_DIR AND Vulkan_FOUND)
    add_library(loom_vma_impl STATIC vma/VmaImplementation.cpp)
    target_include_directories(loom_vma_impl SYSTEM PUBLIC "${LOOM_VMA_INCLUDE_DIR}")
    target_link_libraries(loom_vma_impl PUBLIC Vulkan::Vulkan)
    target_compile_definitions(loom_vma_impl PRIVATE VMA_IMPLEMENTATION)
    target_link_libraries(loom_vma INTERFACE loom_vma_impl)
    set(LOOM_VMA_FOUND TRUE PARENT_SCOPE)
    message(STATUS "Loom: using VMA from ${LOOM_VMA_INCLUDE_DIR}")
elseif(LOOM_FETCH_DEPS)
    include(FetchContent)
    FetchContent_Declare(
        vma
        GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
        GIT_TAG v3.4.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(vma)
    if(TARGET GPUOpen::VulkanMemoryAllocator)
        target_link_libraries(loom_vma INTERFACE GPUOpen::VulkanMemoryAllocator)
    elseif(TARGET VulkanMemoryAllocator)
        target_link_libraries(loom_vma INTERFACE VulkanMemoryAllocator)
    else()
        message(FATAL_ERROR "Loom: VMA was fetched but no known CMake target was defined")
    endif()
    set(LOOM_VMA_FOUND TRUE PARENT_SCOPE)
    message(STATUS "Loom: fetched VMA v3.4.0")
else()
    message(WARNING "Loom: VMA not found and LOOM_FETCH_DEPS=OFF")
endif()

target_link_libraries(loom_third_party INTERFACE loom_vma)

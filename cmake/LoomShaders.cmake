# Compile GLSL shaders to SPIR-V as part of the target build.
#
# Usage:
#   loom_compile_shaders(<target> <define> <shader>...)
#
# <shader> paths are relative to the calling CMakeLists.txt. Each shader is
# compiled to <build>/<caller-binary-dir>/shaders/<target>/<name>.spv and
# <define> is set to that directory, so the sample can locate its assets at
# runtime without hard-coded source paths.

function(loom_compile_shaders target define)
    if(NOT LOOM_GLSLANG_VALIDATOR)
        if(Vulkan_GLSLANG_VALIDATOR_EXECUTABLE)
            set(LOOM_GLSLANG_VALIDATOR
                "${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE}"
                CACHE FILEPATH "glslangValidator executable" FORCE)
        else()
            find_program(
                LOOM_GLSLANG_VALIDATOR
                NAMES glslangValidator
                HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
            )
            if(LOOM_GLSLANG_VALIDATOR)
                set(LOOM_GLSLANG_VALIDATOR
                    "${LOOM_GLSLANG_VALIDATOR}"
                    CACHE FILEPATH "glslangValidator executable" FORCE)
            endif()
        endif()
    endif()
    if(NOT LOOM_GLSLANG_VALIDATOR)
        message(FATAL_ERROR
            "Loom: glslangValidator not found; install the Vulkan SDK or set "
            "LOOM_GLSLANG_VALIDATOR")
    endif()

    set(shader_output_dir
        "${CMAKE_CURRENT_BINARY_DIR}/shaders/${target}")
    set(shader_outputs)

    foreach(shader IN LISTS ARGN)
        get_filename_component(shader_name "${shader}" NAME)
        set(shader_output "${shader_output_dir}/${shader_name}.spv")
        add_custom_command(
            OUTPUT "${shader_output}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_output_dir}"
            COMMAND "${LOOM_GLSLANG_VALIDATOR}" -V
                    "${CMAKE_CURRENT_SOURCE_DIR}/${shader}"
                    -o "${shader_output}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${shader}"
            COMMENT "Compiling shader ${shader}"
            VERBATIM
        )
        list(APPEND shader_outputs "${shader_output}")
    endforeach()

    target_sources(${target} PRIVATE ${shader_outputs})
    target_compile_definitions(
        ${target} PRIVATE "${define}=\"${shader_output_dir}\"")
endfunction()

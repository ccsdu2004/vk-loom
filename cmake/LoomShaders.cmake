# Compile GLSL shaders to SPIR-V as part of the target build.
#
# Usage:
#   loom_compile_shaders(<target> <define> <shader>...)
#   loom_compile_shader_as(<target> <define> <source> <output_name>)
#
# <shader> / <source> paths are relative to the calling CMakeLists.txt. Each
# shader is compiled to <build>/<caller-binary-dir>/shaders/<target>/<name>.spv
# and <define> is set to that directory, so the sample can locate its assets at
# runtime without hard-coded source paths.
#
# loom_compile_shader_as() keeps the runtime .spv name stable while sourcing the
# shader from a shared file, e.g. compiling common/shaders/model_world.vert to
# lit.vert.spv for model_viewer.

function(_loom_require_glslang_validator)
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
endfunction()

function(_loom_add_shader_source target shader_output_dir source output_name)
    set(shader_output "${shader_output_dir}/${output_name}.spv")
    add_custom_command(
        OUTPUT "${shader_output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_output_dir}"
        COMMAND "${LOOM_GLSLANG_VALIDATOR}" -V
                "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
                -o "${shader_output}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
        COMMENT "Compiling shader ${source} -> ${output_name}.spv"
        VERBATIM
    )
    target_sources(${target} PRIVATE "${shader_output}")
endfunction()

function(loom_compile_shader_as target define source output_name)
    _loom_require_glslang_validator()
    set(shader_output_dir
        "${CMAKE_CURRENT_BINARY_DIR}/shaders/${target}")
    _loom_add_shader_source(
        ${target} "${shader_output_dir}" "${source}" "${output_name}")
    target_compile_definitions(
        ${target} PRIVATE "${define}=\"${shader_output_dir}\"")
endfunction()

function(loom_compile_shaders target define)
    _loom_require_glslang_validator()
    set(shader_output_dir
        "${CMAKE_CURRENT_BINARY_DIR}/shaders/${target}")
    foreach(shader IN LISTS ARGN)
        get_filename_component(shader_name "${shader}" NAME)
        _loom_add_shader_source(
            ${target} "${shader_output_dir}" "${shader}" "${shader_name}")
    endforeach()
    target_compile_definitions(
        ${target} PRIVATE "${define}=\"${shader_output_dir}\"")
endfunction()

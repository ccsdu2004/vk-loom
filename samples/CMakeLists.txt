add_executable(loom_glfw_window glfw_window/Main.cpp)
target_link_libraries(loom_glfw_window PRIVATE loom::glfw)

add_executable(loom_window loom_window/Main.cpp)
target_link_libraries(loom_window PRIVATE loom::loom)

if(LOOM_VULKAN_FOUND)
    add_executable(hello_loom hello_loom/Main.cpp)
    target_link_libraries(hello_loom PRIVATE loom::loom)
    loom_compile_shaders(
        hello_loom LOOM_HELLO_SHADER_DIR
        hello_loom/shaders/triangle.vert
        hello_loom/shaders/triangle.frag
        hello_loom/shaders/write_value.comp
    )

    add_executable(rotating_triangle rotating_triangle/Main.cpp)
    target_link_libraries(rotating_triangle PRIVATE loom::loom)
    loom_compile_shaders(
        rotating_triangle LOOM_ROTATING_SHADER_DIR
        rotating_triangle/shaders/rotating.vert
        rotating_triangle/shaders/rotating.frag
    )

    add_executable(tessellation_sample tessellation/Main.cpp)
    target_link_libraries(tessellation_sample PRIVATE loom::loom)
    loom_compile_shaders(
        tessellation_sample LOOM_TESSELLATION_SHADER_DIR
        tessellation/shaders/tess.vert
        tessellation/shaders/tess.tesc
        tessellation/shaders/tess.tese
        tessellation/shaders/tess.frag
    )

    add_executable(geometry_sample geometry/Main.cpp)
    target_link_libraries(geometry_sample PRIVATE loom::loom)
    loom_compile_shaders(
        geometry_sample LOOM_GEOMETRY_SHADER_DIR
        geometry/shaders/geom.vert
        geometry/shaders/geom.geom
        geometry/shaders/geom.frag
    )

    add_executable(obj_model obj_model/Main.cpp)
    target_link_libraries(obj_model PRIVATE loom::loom)
    target_compile_definitions(
        obj_model PRIVATE
        LOOM_OBJ_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/obj_model/assets"
    )
    loom_compile_shaders(
        obj_model LOOM_OBJ_SHADER_DIR
        obj_model/shaders/model.vert
        obj_model/shaders/model.frag
    )

    add_executable(textured_quad textured_quad/Main.cpp)
    target_link_libraries(textured_quad PRIVATE loom::loom)
    target_compile_definitions(
        textured_quad PRIVATE
        LOOM_TEXTURED_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/textured_quad/assets"
    )
    loom_compile_shaders(
        textured_quad LOOM_TEXTURED_SHADER_DIR
        textured_quad/shaders/quad.vert
        textured_quad/shaders/quad.frag
    )

    add_executable(toon_model toon_model/Main.cpp)
    target_link_libraries(toon_model PRIVATE loom::loom)
    target_compile_definitions(
        toon_model PRIVATE
        LOOM_TOON_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/obj_model/assets"
    )
    loom_compile_shaders(
        toon_model LOOM_TOON_SHADER_DIR
        toon_model/shaders/toon.vert
        toon_model/shaders/toon.frag
    )

    add_executable(postprocess postprocess/Main.cpp)
    target_link_libraries(postprocess PRIVATE loom::loom)
    loom_compile_shaders(
        postprocess LOOM_POSTPROCESS_SHADER_DIR
        postprocess/shaders/scene.vert
        postprocess/shaders/scene.frag
        postprocess/shaders/fullscreen.vert
        postprocess/shaders/fullscreen.frag
    )

    add_executable(outline_model outline_model/Main.cpp)
    target_link_libraries(outline_model PRIVATE loom::loom)
    target_compile_definitions(
        outline_model PRIVATE
        LOOM_OUTLINE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/obj_model/assets"
    )
    loom_compile_shaders(
        outline_model LOOM_OUTLINE_SHADER_DIR
        outline_model/shaders/outline.vert
        outline_model/shaders/outline.frag
        outline_model/shaders/model.vert
        outline_model/shaders/model.frag
    )

    add_executable(textured_model textured_model/Main.cpp)
    target_link_libraries(textured_model PRIVATE loom::loom)
    target_compile_definitions(
        textured_model PRIVATE
        LOOM_TEXTURED_MODEL_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/textured_model/assets"
    )
    loom_compile_shaders(
        textured_model LOOM_TEXTURED_MODEL_SHADER_DIR
        textured_model/shaders/model.vert
        textured_model/shaders/model.frag
    )

    add_executable(scene_benchmark scene_benchmark/Main.cpp)
    target_link_libraries(scene_benchmark PRIVATE loom::loom)
    loom_compile_shaders(
        scene_benchmark LOOM_BENCH_SHADER_DIR
        scene_benchmark/shaders/bench.vert
        scene_benchmark/shaders/bench.frag
    )
endif()

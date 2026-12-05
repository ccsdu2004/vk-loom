# Shared asset root for samples that use the repository-level data/ folder.
add_compile_definitions(LOOM_DATA_DIR="${CMAKE_SOURCE_DIR}/data")

# Shared sample utilities (screenshots, etc.).
add_library(loom_samples_common STATIC common/Screenshot.cpp)
target_link_libraries(loom_samples_common PUBLIC loom::loom)
target_include_directories(
    loom_samples_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/common)

# CLI11 is a samples-only dependency.
link_libraries(loom::cli11 loom_samples_common)

if(LOOM_VULKAN_FOUND)
    # Consolidated post-processing gallery.
    add_executable(postfx_gallery postfx_gallery/Main.cpp)
    target_link_libraries(
        postfx_gallery PRIVATE loom::loom loom::importer loom::effex loom::text)
    loom_compile_shaders(
        postfx_gallery LOOM_POSTFX_GALLERY_SHADER_DIR
        postfx_gallery/shaders/scene.vert
        postfx_gallery/shaders/scene.frag
        postfx_gallery/shaders/bloom_scene.vert
        postfx_gallery/shaders/bloom_scene.frag
        postfx_gallery/shaders/copy.frag
        postfx_gallery/shaders/fxaa.frag
        postfx_gallery/shaders/resolve.frag
        postfx_gallery/shaders/ssao.frag
        postfx_gallery/shaders/ssao_composite.frag
        postfx_gallery/shaders/dof.frag
        postfx_gallery/shaders/fog.frag
        postfx_gallery/shaders/rays.frag
        postfx_gallery/shaders/bright.frag
        postfx_gallery/shaders/blur.frag
        postfx_gallery/shaders/bloom_composite.frag
    )
    loom_compile_shader_as(
        postfx_gallery LOOM_POSTFX_GALLERY_SHADER_DIR
        common/shaders/fullscreen.vert fullscreen.vert)
    loom_compile_shader_as(
        postfx_gallery LOOM_POSTFX_GALLERY_SHADER_DIR
        common/shaders/textured_world.vert text3d.vert)
    loom_compile_shaders(
        postfx_gallery LOOM_POSTFX_GALLERY_SHADER_DIR
        text_demo/shaders/text3d.frag)
    loom_compile_shaders(
        postfx_gallery LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    # OBJ model rendering styles.
    add_executable(model_viewer model_viewer/Main.cpp)
    target_link_libraries(model_viewer PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        model_viewer LOOM_MODEL_VIEWER_SHADER_DIR
        model_viewer/shaders/outline.vert
        model_viewer/shaders/outline.frag
        model_viewer/shaders/textured.vert
        model_viewer/shaders/textured.frag
    )
    loom_compile_shader_as(
        model_viewer LOOM_MODEL_VIEWER_SHADER_DIR
        common/shaders/model_world.vert lit.vert)
    loom_compile_shader_as(
        model_viewer LOOM_MODEL_VIEWER_SHADER_DIR
        common/shaders/model_world.vert toon.vert)
    loom_compile_shader_as(
        model_viewer LOOM_MODEL_VIEWER_SHADER_DIR
        common/shaders/model_world.vert outline_body.vert)

    # glTF import modes.
    add_executable(gltf_viewer gltf_viewer/Main.cpp)
    target_link_libraries(
        gltf_viewer PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        gltf_viewer LOOM_GLTF_VIEWER_SHADER_DIR
        gltf_viewer/shaders/model.frag
        gltf_viewer/shaders/material.vert
        gltf_viewer/shaders/material.frag
        gltf_viewer/shaders/scene.frag
    )
    loom_compile_shader_as(
        gltf_viewer LOOM_GLTF_VIEWER_SHADER_DIR
        common/shaders/model_world.vert model.vert)
    loom_compile_shader_as(
        gltf_viewer LOOM_GLTF_VIEWER_SHADER_DIR
        common/shaders/model_uv_lit.vert scene.vert)
    loom_compile_shaders(
        gltf_viewer LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    # Skinning: single clip, blending and instanced.
    add_executable(skinned_demo skinned_demo/Main.cpp)
    target_link_libraries(
        skinned_demo PRIVATE loom::loom loom::importer loom::animation Vulkan::Vulkan)
    loom_compile_shaders(
        skinned_demo LOOM_SKINNED_DEMO_SHADER_DIR
        skinned_demo/shaders/skin.vert
        skinned_demo/shaders/skin.frag
        skinned_demo/shaders/skin_instanced.vert
        skinned_demo/shaders/skin_instanced.frag
    )

    # Text: styles, layout, SDF and 3D.
    add_executable(text_demo text_demo/Main.cpp)
    target_link_libraries(text_demo PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        text_demo/shaders/text3d.frag
        text_demo/shaders/cube.frag
    )
    loom_compile_shader_as(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        common/shaders/model_world.vert cube.vert)
    loom_compile_shader_as(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        common/shaders/text.vert text.vert)
    loom_compile_shader_as(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        common/shaders/text.frag text.frag)
    loom_compile_shader_as(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        common/shaders/text_sdf.frag text_sdf.frag)
    loom_compile_shader_as(
        text_demo LOOM_TEXT_DEMO_SHADER_DIR
        common/shaders/textured_world.vert text3d.vert)

    # Textures: basic sampling, custom sampler, array and ops.
    add_executable(texture_demo texture_demo/Main.cpp)
    target_link_libraries(
        texture_demo PRIVATE loom::loom loom::importer loom::effex)
    loom_compile_shaders(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        texture_demo/shaders/array.frag
    )
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured_world.vert array.vert)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured_world.vert ops.vert)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured_world.vert quad.vert)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured_world.vert sampler.vert)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured.frag ops.frag)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured.frag quad.frag)
    loom_compile_shader_as(
        texture_demo LOOM_TEXTURE_DEMO_SHADER_DIR
        common/shaders/textured.frag sampler.frag)

    # Shadows: single map and cascades.
    add_executable(shadow_demo shadow_demo/Main.cpp)
    target_link_libraries(shadow_demo PRIVATE loom::loom)
    loom_compile_shaders(
        shadow_demo LOOM_SHADOW_DEMO_SHADER_DIR
        shadow_demo/shaders/single_shadow.vert
        shadow_demo/shaders/single_scene.frag
        shadow_demo/shaders/cascaded_shadow.vert
        shadow_demo/shaders/cascaded_scene.frag
    )
    loom_compile_shader_as(
        shadow_demo LOOM_SHADOW_DEMO_SHADER_DIR
        common/shaders/model_world.vert single_scene.vert)
    loom_compile_shader_as(
        shadow_demo LOOM_SHADOW_DEMO_SHADER_DIR
        common/shaders/model_lit.vert cascaded_scene.vert)
    loom_compile_shader_as(
        shadow_demo LOOM_SHADOW_DEMO_SHADER_DIR
        common/shaders/empty.frag single_shadow.frag)
    loom_compile_shader_as(
        shadow_demo LOOM_SHADOW_DEMO_SHADER_DIR
        common/shaders/empty.frag cascaded_shadow.frag)

    # PBR: direct lighting and IBL.
    add_executable(pbr_demo pbr_demo/Main.cpp)
    target_link_libraries(pbr_demo PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        pbr_demo LOOM_PBR_DEMO_SHADER_DIR
        pbr_demo/shaders/pbr_direct.frag
        pbr_demo/shaders/pbr_ibl.frag
        pbr_demo/shaders/environment.frag
    )
    loom_compile_shader_as(
        pbr_demo LOOM_PBR_DEMO_SHADER_DIR
        common/shaders/model_world.vert pbr.vert)
    loom_compile_shader_as(
        pbr_demo LOOM_PBR_DEMO_SHADER_DIR
        common/shaders/environment.vert environment.vert)

    # HUD and GPU profiling.
    add_executable(gpu_stats gpu_stats/Main.cpp)
    target_link_libraries(gpu_stats PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        gpu_stats LOOM_GPU_STATS_SHADER_DIR
        gpu_stats/shaders/scene.frag
        gpu_stats/shaders/work.comp
    )
    loom_compile_shader_as(
        gpu_stats LOOM_GPU_STATS_SHADER_DIR
        common/shaders/model_world.vert scene.vert)
    loom_compile_shaders(
        gpu_stats LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    # Input attachment and multi-subpass paths.
    add_executable(subpass_demo subpass_demo/Main.cpp)
    target_link_libraries(subpass_demo PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        subpass_demo LOOM_SUBPASS_DEMO_SHADER_DIR
        subpass_demo/shaders/input_scene.vert
        subpass_demo/shaders/input_scene.frag
        subpass_demo/shaders/subpass_scene.frag
        subpass_demo/shaders/composite.frag
    )
    loom_compile_shader_as(
        subpass_demo LOOM_SUBPASS_DEMO_SHADER_DIR
        common/shaders/model_world.vert subpass_scene.vert)
    loom_compile_shader_as(
        subpass_demo LOOM_SUBPASS_DEMO_SHADER_DIR
        common/shaders/position.vert composite.vert)

    # Temporal anti-aliasing: jittered scene + history reprojection.
    add_executable(taa_demo taa_demo/Main.cpp)
    target_link_libraries(
        taa_demo PRIVATE loom::loom loom::effex loom::geometry)
    loom_compile_shaders(
        taa_demo LOOM_TAA_SHADER_DIR
        taa_demo/shaders/scene.vert
        taa_demo/shaders/scene.frag
        taa_demo/shaders/taa_resolve.frag
        taa_demo/shaders/copy.frag
    )
    loom_compile_shader_as(
        taa_demo LOOM_TAA_SHADER_DIR
        common/shaders/fullscreen.vert fullscreen.vert)

    # LUT-free morphological anti-aliasing.
    add_executable(smaa_demo smaa_demo/Main.cpp)
    target_link_libraries(
        smaa_demo PRIVATE loom::loom loom::effex loom::geometry)
    loom_compile_shaders(
        smaa_demo LOOM_SMAA_SHADER_DIR
        smaa_demo/shaders/scene.vert
        smaa_demo/shaders/scene.frag
        smaa_demo/shaders/edge.frag
        smaa_demo/shaders/blend.frag
    )
    loom_compile_shader_as(
        smaa_demo LOOM_SMAA_SHADER_DIR
        common/shaders/fullscreen.vert fullscreen.vert)

    # LOD: sphere levels and chunked terrain.
    add_executable(lod_demo lod_demo/Main.cpp)
    target_link_libraries(
        lod_demo PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        lod_demo LOOM_LOD_DEMO_SHADER_DIR
        lod_demo/shaders/lod.frag
        lod_demo/shaders/terrain.frag
    )
    loom_compile_shader_as(
        lod_demo LOOM_LOD_DEMO_SHADER_DIR
        common/shaders/model_uv.vert lod.vert)
    loom_compile_shader_as(
        lod_demo LOOM_LOD_DEMO_SHADER_DIR
        common/shaders/model_uv.vert terrain.vert)
    loom_compile_shader_as(
        lod_demo LOOM_LOD_DEMO_SHADER_DIR
        common/shaders/text.vert text.vert)
    loom_compile_shader_as(
        lod_demo LOOM_LOD_DEMO_SHADER_DIR
        common/shaders/text.frag text.frag)

    # Reflections: planar and dynamic cubemap.
    add_executable(reflection_demo reflection_demo/Main.cpp)
    target_link_libraries(
        reflection_demo PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        reflection_demo LOOM_REFLECTION_DEMO_SHADER_DIR
        reflection_demo/shaders/planar_scene.frag
        reflection_demo/shaders/planar_ground.vert
        reflection_demo/shaders/planar_ground.frag
        reflection_demo/shaders/cube_scene.frag
        reflection_demo/shaders/cube_reflect.frag
    )
    loom_compile_shader_as(
        reflection_demo LOOM_REFLECTION_DEMO_SHADER_DIR
        common/shaders/model_uv.vert cube_scene.vert)
    loom_compile_shader_as(
        reflection_demo LOOM_REFLECTION_DEMO_SHADER_DIR
        common/shaders/model_lit.vert cube_reflect.vert)
    loom_compile_shader_as(
        reflection_demo LOOM_REFLECTION_DEMO_SHADER_DIR
        common/shaders/model_lit.vert planar_scene.vert)
    loom_compile_shaders(
        reflection_demo LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    # Instancing: cubes and camera-facing billboards.
    add_executable(instancing_demo instancing_demo/Main.cpp)
    target_link_libraries(
        instancing_demo PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        instancing_demo LOOM_INSTANCING_DEMO_SHADER_DIR
        instancing_demo/shaders/instance.vert
        instancing_demo/shaders/instance.frag
        instancing_demo/shaders/billboard.vert
        instancing_demo/shaders/billboard.frag
    )

    # Pipeline cache, diagnostics and fullscreen DPI.
    add_executable(debug_tools debug_tools/Main.cpp)
    target_link_libraries(debug_tools PRIVATE loom::loom loom::text)
    loom_compile_shader_as(
        debug_tools LOOM_DEBUG_TOOLS_SHADER_DIR
        common/shaders/model_lit.vert object.vert)
    loom_compile_shader_as(
        debug_tools LOOM_DEBUG_TOOLS_SHADER_DIR
        common/shaders/model_lit.vert debug.vert)
    loom_compile_shader_as(
        debug_tools LOOM_DEBUG_TOOLS_SHADER_DIR
        common/shaders/debug.frag object.frag)
    loom_compile_shader_as(
        debug_tools LOOM_DEBUG_TOOLS_SHADER_DIR
        common/shaders/debug.frag debug.frag)
    loom_compile_shaders(
        debug_tools LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(hello_loom hello_loom/Main.cpp)
    target_link_libraries(hello_loom PRIVATE loom::loom)
    loom_compile_shaders(
        hello_loom LOOM_HELLO_SHADER_DIR
        hello_loom/shaders/triangle.frag
        hello_loom/shaders/write_value.comp
    )
    loom_compile_shader_as(
        hello_loom LOOM_HELLO_SHADER_DIR
        common/shaders/position.vert triangle.vert)

    if(TARGET loom::prototype)
        add_executable(prototype_demo prototype_demo/Main.cpp)
        target_link_libraries(
            prototype_demo PRIVATE loom::prototype loom::cli11)
        target_compile_definitions(
            prototype_demo PRIVATE
            "LOOM_PROTOTYPE_DEMO_DEFAULT_MESH=\"${CMAKE_SOURCE_DIR}/data/model/dragon.obj\"")
    endif()

    add_executable(triangle_pipeline triangle_pipeline/Main.cpp)
    target_link_libraries(
        triangle_pipeline PRIVATE loom::loom loom::geometry loom::cli11)
    loom_compile_shaders(
        triangle_pipeline LOOM_TRIANGLE_PIPELINE_SHADER_DIR
        triangle_pipeline/shaders/rotating.frag
        triangle_pipeline/shaders/geom.geom
        triangle_pipeline/shaders/geom.frag
        triangle_pipeline/shaders/tess.vert
        triangle_pipeline/shaders/tess.tesc
        triangle_pipeline/shaders/tess.tese
        triangle_pipeline/shaders/tess.frag
    )
    loom_compile_shader_as(
        triangle_pipeline LOOM_TRIANGLE_PIPELINE_SHADER_DIR
        common/shaders/position_world.vert rotating.vert)
    loom_compile_shader_as(
        triangle_pipeline LOOM_TRIANGLE_PIPELINE_SHADER_DIR
        common/shaders/position_world.vert geom.vert)

    add_executable(scene_benchmark scene_benchmark/Main.cpp)
    target_link_libraries(scene_benchmark PRIVATE loom::loom)
    loom_compile_shaders(
        scene_benchmark LOOM_BENCH_SHADER_DIR
        scene_benchmark/shaders/bench.vert
        scene_benchmark/shaders/bench.frag
    )

    add_executable(multi_pipeline multi_pipeline/Main.cpp)
    target_link_libraries(multi_pipeline PRIVATE loom::loom)
    loom_compile_shaders(
        multi_pipeline LOOM_MULTI_PIPELINE_SHADER_DIR
        multi_pipeline/shaders/multi.frag
        multi_pipeline/shaders/flat.frag
    )
    loom_compile_shader_as(
        multi_pipeline LOOM_MULTI_PIPELINE_SHADER_DIR
        common/shaders/model_world.vert multi.vert)

    add_executable(deferred_lighting deferred_lighting/Main.cpp)
    target_link_libraries(
        deferred_lighting PRIVATE loom::loom loom::effex loom::text)
    loom_compile_shaders(
        deferred_lighting LOOM_DEFERRED_SHADER_DIR
        deferred_lighting/shaders/gbuffer.frag
        deferred_lighting/shaders/lighting.vert
        deferred_lighting/shaders/lighting.frag
    )
    loom_compile_shader_as(
        deferred_lighting LOOM_DEFERRED_SHADER_DIR
        common/shaders/object_uv.vert gbuffer.vert)
    loom_compile_shaders(
        deferred_lighting LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(secondary_commands secondary_commands/Main.cpp)
    target_link_libraries(secondary_commands PRIVATE loom::loom Vulkan::Vulkan)
    target_include_directories(secondary_commands PRIVATE
        ${CMAKE_SOURCE_DIR}/loom/loom/src/private
    )
    loom_compile_shaders(
        secondary_commands LOOM_SECONDARY_SHADER_DIR
        secondary_commands/shaders/write.comp
    )

    add_executable(texel_buffer texel_buffer/Main.cpp)
    target_link_libraries(texel_buffer PRIVATE loom::loom Vulkan::Vulkan)
    loom_compile_shaders(
        texel_buffer LOOM_TEXEL_SHADER_DIR
        texel_buffer/shaders/texel.vert
        texel_buffer/shaders/texel.frag
    )

    add_executable(skybox skybox/Main.cpp)
    target_link_libraries(skybox PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        skybox LOOM_SKYBOX_SHADER_DIR
        skybox/shaders/skybox.frag
    )
    loom_compile_shader_as(
        skybox LOOM_SKYBOX_SHADER_DIR
        common/shaders/environment.vert skybox.vert)

    add_executable(ui_widgets ui_widgets/Main.cpp)
    target_link_libraries(
        ui_widgets PRIVATE loom::loom loom::importer loom::text loom::ui)

    add_executable(mouse_control mouse_control/Main.cpp)
    target_link_libraries(mouse_control PRIVATE loom::loom)
    loom_compile_shaders(
        mouse_control LOOM_MOUSE_SHADER_DIR
        mouse_control/shaders/cube.frag
    )
    loom_compile_shader_as(
        mouse_control LOOM_MOUSE_SHADER_DIR
        common/shaders/model_world.vert cube.vert)

    add_executable(normal_mapping normal_mapping/Main.cpp)
    target_link_libraries(
        normal_mapping PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        normal_mapping LOOM_NORMAL_SHADER_DIR
        normal_mapping/shaders/normal.vert
        normal_mapping/shaders/normal.frag
    )
    loom_compile_shaders(
        normal_mapping LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(point_lights point_lights/Main.cpp)
    target_link_libraries(
        point_lights PRIVATE loom::loom loom::text
    )
    loom_compile_shaders(
        point_lights LOOM_POINT_LIGHTS_SHADER_DIR
        point_lights/shaders/lit.frag
        point_lights/shaders/marker.vert
        point_lights/shaders/marker.frag
    )
    loom_compile_shader_as(
        point_lights LOOM_POINT_LIGHTS_SHADER_DIR
        common/shaders/model_lit.vert lit.vert)
    loom_compile_shaders(
        point_lights LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(tiled_light_culling tiled_light_culling/Main.cpp)
    target_link_libraries(
        tiled_light_culling PRIVATE loom::loom loom::importer loom::text
                                     Vulkan::Vulkan
    )
    loom_compile_shaders(
        tiled_light_culling LOOM_TILED_SHADER_DIR
        tiled_light_culling/shaders/cull.comp
        tiled_light_culling/shaders/scene.vert
        tiled_light_culling/shaders/scene.frag
    )
    loom_compile_shaders(
        tiled_light_culling LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(particle_demo particle_demo/Main.cpp)
    target_link_libraries(particle_demo PRIVATE loom::loom loom::effex loom::text)
    loom_compile_shaders(
        particle_demo LOOM_PARTICLE_DEMO_SHADER_DIR
        particle_demo/shaders/particle.vert
        particle_demo/shaders/particle.frag
    )
    loom_compile_shaders(
        particle_demo LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(gpu_particles gpu_particles/Main.cpp)
    target_link_libraries(
        gpu_particles PRIVATE loom::loom loom::effex loom::text
    )
    loom_compile_shaders(
        gpu_particles LOOM_PARTICLE_SHADER_DIR
        gpu_particles/shaders/update.comp
        gpu_particles/shaders/particle.vert
        gpu_particles/shaders/particle.frag
    )
    loom_compile_shaders(
        gpu_particles LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    if(TARGET loom::prototype)
        add_executable(shader_hot_reload shader_hot_reload/Main.cpp)
        target_link_libraries(
            shader_hot_reload PRIVATE loom::loom loom::importer loom::effex
                                       loom::text loom::prototype
        )
        loom_compile_shaders(
            shader_hot_reload LOOM_HOT_SHADER_DIR
            shader_hot_reload/shaders/hot.frag
        )
        loom_compile_shader_as(
            shader_hot_reload LOOM_HOT_SHADER_DIR
            common/shaders/fullscreen.vert fullscreen.vert)
        loom_compile_shaders(
            shader_hot_reload LOOM_TEXT_SHADER_DIR
            common/shaders/text.vert
            common/shaders/text.frag
        )
        target_compile_definitions(
            shader_hot_reload PRIVATE
            "LOOM_HOT_SOURCE_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/shader_hot_reload/shaders/hot.frag\""
            "LOOM_GLSLANG_VALIDATOR=\"${LOOM_GLSLANG_VALIDATOR}\""
        )
    endif()

    add_executable(manipulator_demo manipulator_demo/Main.cpp)
    target_link_libraries(
        manipulator_demo PRIVATE
        loom::manipulator loom::scene loom::input loom::world loom::text
    )
    loom_compile_shaders(
        manipulator_demo LOOM_MANIPULATOR_SHADER_DIR
        manipulator_demo/shaders/object.frag
        manipulator_demo/shaders/earth.vert
        manipulator_demo/shaders/earth.frag
        manipulator_demo/shaders/gizmo.vert
        manipulator_demo/shaders/gizmo.frag
    )
    loom_compile_shader_as(
        manipulator_demo LOOM_MANIPULATOR_SHADER_DIR
        common/shaders/object_uv.vert object.vert)
    loom_compile_shaders(
        manipulator_demo LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(water water/Main.cpp)
    target_link_libraries(water PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        water LOOM_WATER_SHADER_DIR
        water/shaders/water.vert
        water/shaders/water.frag
        water/shaders/scene.frag
    )
    loom_compile_shader_as(
        water LOOM_WATER_SHADER_DIR
        common/shaders/model_lit.vert scene.vert)
    loom_compile_shaders(
        water LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(morph_target morph_target/Main.cpp)
    target_link_libraries(
        morph_target PRIVATE loom::loom loom::importer loom::text
                              Vulkan::Vulkan
    )
    loom_compile_shaders(
        morph_target LOOM_MORPH_SHADER_DIR
        morph_target/shaders/morph.vert
        morph_target/shaders/morph.frag
    )
    loom_compile_shaders(
        morph_target LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(multiview multiview/Main.cpp)
    target_link_libraries(multiview PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        multiview LOOM_MULTIVIEW_SHADER_DIR
        multiview/shaders/object.vert
        multiview/shaders/object.frag
    )
    loom_compile_shaders(
        multiview LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(scene_demo scene_demo/Main.cpp)
    target_link_libraries(
        scene_demo PRIVATE
        loom::loom loom::geometry loom::scene loom::manipulator loom::input loom::text
    )
    loom_compile_shaders(
        scene_demo LOOM_SCENE_DEMO_SHADER_DIR
        scene_demo/shaders/scene.vert
        scene_demo/shaders/scene.frag
    )
    loom_compile_shaders(
        scene_demo LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(showcase showcase/Main.cpp)
    target_link_libraries(
        showcase PRIVATE loom::loom loom::geometry loom::importer loom::effex loom::text loom::ui)
    target_compile_definitions(
        showcase PRIVATE
        LOOM_POSTFX_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders/postfx_gallery"
        LOOM_PARTICLE_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders/particle_demo")
    add_dependencies(showcase postfx_gallery particle_demo)
    loom_compile_shaders(
        showcase LOOM_SHOWCASE_SHADER_DIR
        showcase/shaders/showcase.vert
        showcase/shaders/showcase.frag
        showcase/shaders/showcase_shadow.vert
        showcase/shaders/showcase_shadow.frag
        showcase/shaders/showcase_composite.frag
        showcase/shaders/showcase_background.frag
        showcase/shaders/spark.frag
        particle_demo/shaders/particle.vert
    )

    add_executable(geometry_gallery geometry_gallery/Main.cpp)
    target_link_libraries(
        geometry_gallery PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        geometry_gallery LOOM_GALLERY_SHADER_DIR
        geometry_gallery/shaders/geometry.frag
    )
    loom_compile_shader_as(
        geometry_gallery LOOM_GALLERY_SHADER_DIR
        common/shaders/model_uv_lit.vert geometry.vert)
    loom_compile_shaders(
        geometry_gallery LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(headless_offscreen headless_offscreen/Main.cpp)
    target_link_libraries(headless_offscreen PRIVATE loom::loom)
    loom_compile_shaders(
        headless_offscreen LOOM_HEADLESS_SHADER_DIR
        headless_offscreen/shaders/triangle.vert
        headless_offscreen/shaders/triangle.frag
    )

    add_executable(async_transfer async_transfer/Main.cpp)
    target_link_libraries(async_transfer PRIVATE loom::loom Vulkan::Vulkan)
    loom_compile_shaders(
        async_transfer LOOM_ASYNC_TRANSFER_SHADER_DIR
        async_transfer/shaders/triangle.vert
        async_transfer/shaders/triangle.frag
    )

    add_executable(async_compute async_compute/Main.cpp)
    target_link_libraries(async_compute PRIVATE loom::loom Vulkan::Vulkan)
    loom_compile_shaders(
        async_compute LOOM_ASYNC_COMPUTE_SHADER_DIR
        async_compute/shaders/fill.comp
    )

    add_executable(descriptor_indexing descriptor_indexing/Main.cpp)
    target_link_libraries(descriptor_indexing PRIVATE loom::loom)
    loom_compile_shaders(
        descriptor_indexing LOOM_DESCRIPTOR_INDEXING_SHADER_DIR
        descriptor_indexing/shaders/fullscreen.vert
        descriptor_indexing/shaders/indexed.frag
    )
endif()

# Smoke tests: every sample must survive one frame. Window creation makes
# these tests require a display; use `ctest -LE requires_display` to skip.
set(loom_sample_targets
)
if(LOOM_VULKAN_FOUND)
    list(APPEND loom_sample_targets
        postfx_gallery
        model_viewer
        gltf_viewer
        skinned_demo
        text_demo
        texture_demo
        shadow_demo
        pbr_demo
        gpu_stats
        subpass_demo
        taa_demo
        smaa_demo
        lod_demo
        reflection_demo
        instancing_demo
        debug_tools
        hello_loom
        prototype_demo
        triangle_pipeline
        scene_benchmark
        multi_pipeline
        deferred_lighting
        secondary_commands
        texel_buffer
        skybox
        ui_widgets
        mouse_control
        normal_mapping
        point_lights
        tiled_light_culling
        gpu_particles
        particle_demo
        shader_hot_reload
        manipulator_demo
        water
        morph_target
        multiview
        scene_demo
        showcase
        geometry_gallery
        headless_offscreen
        async_transfer
        async_compute
        descriptor_indexing
    )
endif()

# Geometry primitives live in the loom-geometry helper library.
if(TARGET loom::geometry)
    foreach(sample_target IN LISTS loom_sample_targets)
        if(TARGET ${sample_target})
            target_link_libraries(${sample_target} PRIVATE loom::geometry)
        endif()
    endforeach()
endif()

# Golden-image test: deterministic headless render compared with tolerance.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    foreach(golden_sample IN ITEMS headless_offscreen async_transfer
                                   descriptor_indexing)
        if(TARGET ${golden_sample})
            add_test(
                NAME golden_${golden_sample}
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/golden_image/run_golden.py
                    --sample $<TARGET_FILE:${golden_sample}>
                    --reference
                        ${CMAKE_CURRENT_SOURCE_DIR}/../test/assets/golden/${golden_sample}.ppm
                    --actual
                        ${CMAKE_CURRENT_BINARY_DIR}/golden/${golden_sample}.ppm
                    --size 64
            )
            set_tests_properties(
                golden_${golden_sample}
                PROPERTIES LABELS "golden;samples"
            )
        endif()
    endforeach()
endif()

foreach(sample_target IN LISTS loom_sample_targets)
    if(TARGET ${sample_target})
        add_test(
            NAME sample_${sample_target}
            COMMAND $<TARGET_FILE:${sample_target}> --frames 1
        )
        if(sample_target STREQUAL "headless_offscreen" OR
           sample_target STREQUAL "async_transfer" OR
           sample_target STREQUAL "async_compute" OR
           sample_target STREQUAL "descriptor_indexing")
            set_tests_properties(
                sample_${sample_target}
                PROPERTIES LABELS "samples"
            )
        else()
            set_tests_properties(
                sample_${sample_target}
                PROPERTIES LABELS "requires_display;samples"
            )
        endif()
    endif()
endforeach()

# Non-default modes for samples merged from multiple demos. The default mode
# is already covered by the smoke test above.
function(loom_add_sample_mode_test target test_name)
    if(NOT TARGET ${target})
        return()
    endif()
    add_test(
        NAME sample_${target}_${test_name}
        COMMAND $<TARGET_FILE:${target}> --frames 1 ${ARGN}
    )
    set_tests_properties(
        sample_${target}_${test_name}
        PROPERTIES LABELS "requires_display;samples;modes"
    )
endfunction()

if(LOOM_VULKAN_FOUND)
    loom_add_sample_mode_test(postfx_gallery copy --effect copy)
    loom_add_sample_mode_test(postfx_gallery ssaa --effect ssaa)
    loom_add_sample_mode_test(postfx_gallery msaa --effect msaa)
    loom_add_sample_mode_test(postfx_gallery ssao --effect ssao)
    loom_add_sample_mode_test(postfx_gallery dof --effect dof)
    loom_add_sample_mode_test(postfx_gallery fog --effect fog)
    loom_add_sample_mode_test(postfx_gallery godrays --effect godrays)
    loom_add_sample_mode_test(postfx_gallery bloom --effect bloom)

    # MSAA color+depth resolve through the legacy render-pass path (no dynamic
    # rendering). Exercises the RenderPass2 resolve attachments.
    if(TARGET postfx_gallery)
        add_test(
            NAME sample_postfx_gallery_legacy_msaa
            COMMAND $<TARGET_FILE:postfx_gallery> --frames 1 --effect msaa)
        set_tests_properties(
            sample_postfx_gallery_legacy_msaa
            PROPERTIES
                ENVIRONMENT "LOOM_FORCE_LEGACY_RENDER_PASS=1"
                LABELS "requires_display;samples;modes")
    endif()

    loom_add_sample_mode_test(showcase aa_off --aa off)

    loom_add_sample_mode_test(model_viewer toon --mode toon)
    loom_add_sample_mode_test(model_viewer outline --mode outline)
    loom_add_sample_mode_test(model_viewer textured --mode textured)

    loom_add_sample_mode_test(gltf_viewer materials --mode materials)
    loom_add_sample_mode_test(gltf_viewer scene --mode scene)

    loom_add_sample_mode_test(skinned_demo blend --mode blend)
    loom_add_sample_mode_test(skinned_demo instanced --mode instanced)

    loom_add_sample_mode_test(text_demo layout --mode layout)
    loom_add_sample_mode_test(text_demo sdf --mode sdf)
    loom_add_sample_mode_test(text_demo 3d --mode 3d)

    loom_add_sample_mode_test(texture_demo custom --mode custom)
    loom_add_sample_mode_test(texture_demo array --mode array)
    loom_add_sample_mode_test(texture_demo ops --mode ops)

    loom_add_sample_mode_test(shadow_demo cascaded --mode cascaded)
    loom_add_sample_mode_test(pbr_demo ibl --mode ibl)
    loom_add_sample_mode_test(subpass_demo subpasses --mode subpasses)
    loom_add_sample_mode_test(subpass_demo msaa --mode msaa)
    loom_add_sample_mode_test(lod_demo terrain --mode terrain)
    loom_add_sample_mode_test(reflection_demo cubemap --mode cubemap)
    loom_add_sample_mode_test(instancing_demo billboards --mode billboards)

    loom_add_sample_mode_test(debug_tools diagnostics --mode diagnostics)
    loom_add_sample_mode_test(debug_tools fullscreen --mode fullscreen)

    loom_add_sample_mode_test(triangle_pipeline geometry --mode geometry)
    loom_add_sample_mode_test(triangle_pipeline tessellation
                              --mode tessellation)

    loom_add_sample_mode_test(manipulator_demo earth --world earth)
endif()

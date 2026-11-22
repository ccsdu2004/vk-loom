# Shared asset root for samples that use the repository-level data/ folder.
add_compile_definitions(LOOM_DATA_DIR="${CMAKE_SOURCE_DIR}/data")

# CLI11 is a samples-only dependency.
link_libraries(loom::cli11)

add_executable(loom_glfw_window glfw_window/Main.cpp)
target_link_libraries(loom_glfw_window PRIVATE loom::glfw loom::cli11)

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
    target_link_libraries(obj_model PRIVATE loom::loom loom::importer)
    target_compile_definitions(
        obj_model PRIVATE
        LOOM_OBJ_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/obj_model/assets"
    )
    loom_compile_shaders(
        obj_model LOOM_OBJ_SHADER_DIR
        obj_model/shaders/model.vert
        obj_model/shaders/model.frag
    )

    add_executable(gltf_model gltf_model/Main.cpp)
    target_link_libraries(gltf_model PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        gltf_model LOOM_GLTF_SHADER_DIR
        gltf_model/shaders/model.vert
        gltf_model/shaders/model.frag
    )

    add_executable(textured_quad textured_quad/Main.cpp)
    target_link_libraries(textured_quad PRIVATE loom::loom loom::importer)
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
    target_link_libraries(toon_model PRIVATE loom::loom loom::importer)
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
    target_link_libraries(outline_model PRIVATE loom::loom loom::importer)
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
    target_link_libraries(textured_model PRIVATE loom::loom loom::importer)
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

    add_executable(instancing instancing/Main.cpp)
    target_link_libraries(instancing PRIVATE loom::loom)
    loom_compile_shaders(
        instancing LOOM_INSTANCING_SHADER_DIR
        instancing/shaders/instance.vert
        instancing/shaders/instance.frag
    )

    add_executable(wireframe wireframe/Main.cpp)
    target_link_libraries(wireframe PRIVATE loom::loom)
    loom_compile_shaders(
        wireframe LOOM_WIREFRAME_SHADER_DIR
        wireframe/shaders/wire.vert
        wireframe/shaders/wire.frag
    )

    add_executable(blend blend/Main.cpp)
    target_link_libraries(blend PRIVATE loom::loom)
    loom_compile_shaders(
        blend LOOM_BLEND_SHADER_DIR
        blend/shaders/blend.vert
        blend/shaders/blend.frag
    )

    add_executable(multi_pipeline multi_pipeline/Main.cpp)
    target_link_libraries(multi_pipeline PRIVATE loom::loom)
    loom_compile_shaders(
        multi_pipeline LOOM_MULTI_PIPELINE_SHADER_DIR
        multi_pipeline/shaders/multi.vert
        multi_pipeline/shaders/multi.frag
        multi_pipeline/shaders/flat.frag
    )

    add_executable(custom_sampler custom_sampler/Main.cpp)
    target_link_libraries(custom_sampler PRIVATE loom::loom loom::importer)
    target_compile_definitions(
        custom_sampler PRIVATE
        LOOM_SAMPLER_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/custom_sampler"
    )
    loom_compile_shaders(
        custom_sampler LOOM_SAMPLER_SHADER_DIR
        custom_sampler/shaders/sampler.vert
        custom_sampler/shaders/sampler.frag
    )

    add_executable(multi_subpass multi_subpass/Main.cpp)
    target_link_libraries(multi_subpass PRIVATE loom::loom)
    loom_compile_shaders(
        multi_subpass LOOM_MULTI_SUBPASS_SHADER_DIR
        multi_subpass/shaders/scene.vert
        multi_subpass/shaders/scene.frag
        multi_subpass/shaders/composite.vert
        multi_subpass/shaders/composite.frag
    )

    add_executable(deferred_lighting deferred_lighting/Main.cpp)
    target_link_libraries(
        deferred_lighting PRIVATE loom::loom loom::effex loom::text)
    loom_compile_shaders(
        deferred_lighting LOOM_DEFERRED_SHADER_DIR
        deferred_lighting/shaders/gbuffer.vert
        deferred_lighting/shaders/gbuffer.frag
        deferred_lighting/shaders/lighting.vert
        deferred_lighting/shaders/lighting.frag
    )
    loom_compile_shaders(
        deferred_lighting LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(pipeline_cache pipeline_cache/Main.cpp)
    target_link_libraries(
        pipeline_cache PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        pipeline_cache LOOM_PIPELINE_CACHE_SHADER_DIR
        pipeline_cache/shaders/object.vert
        pipeline_cache/shaders/object.frag
    )
    loom_compile_shaders(
        pipeline_cache LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(render_diagnostics render_diagnostics/Main.cpp)
    target_link_libraries(
        render_diagnostics PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        render_diagnostics LOOM_DIAGNOSTICS_SHADER_DIR
        render_diagnostics/shaders/debug.vert
        render_diagnostics/shaders/debug.frag
    )
    loom_compile_shaders(
        render_diagnostics LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(fullscreen_dpi fullscreen_dpi/Main.cpp)
    target_link_libraries(
        fullscreen_dpi PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        fullscreen_dpi LOOM_FULLSCREEN_SHADER_DIR
        pipeline_cache/shaders/object.vert
        pipeline_cache/shaders/object.frag
    )
    loom_compile_shaders(
        fullscreen_dpi LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(input_attachment input_attachment/Main.cpp)
    target_link_libraries(input_attachment PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        input_attachment LOOM_INPUT_SHADER_DIR
        input_attachment/shaders/scene.vert
        input_attachment/shaders/scene.frag
        input_attachment/shaders/composite.vert
        input_attachment/shaders/composite.frag
    )

    add_executable(secondary_commands secondary_commands/Main.cpp)
    target_link_libraries(secondary_commands PRIVATE loom::loom Vulkan::Vulkan)
    target_include_directories(secondary_commands PRIVATE
        ${CMAKE_SOURCE_DIR}/loom/src/private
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

    add_executable(texture_array texture_array/Main.cpp)
    target_link_libraries(texture_array PRIVATE loom::loom loom::importer)
    target_compile_definitions(
        texture_array PRIVATE
        LOOM_ARRAY_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/texture_array"
    )
    loom_compile_shaders(
        texture_array LOOM_ARRAY_SHADER_DIR
        texture_array/shaders/array.vert
        texture_array/shaders/array.frag
    )

    add_executable(texture_ops texture_ops/Main.cpp)
    target_link_libraries(texture_ops PRIVATE loom::loom loom::importer)
    target_compile_definitions(
        texture_ops PRIVATE
        LOOM_TEXOPS_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/texture_ops"
    )
    loom_compile_shaders(
        texture_ops LOOM_TEXOPS_SHADER_DIR
        texture_ops/shaders/ops.vert
        texture_ops/shaders/ops.frag
    )

    add_executable(skybox skybox/Main.cpp)
    target_link_libraries(skybox PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        skybox LOOM_SKYBOX_SHADER_DIR
        skybox/shaders/skybox.vert
        skybox/shaders/skybox.frag
    )

    add_executable(freetype_text freetype_text/Main.cpp)
    target_link_libraries(freetype_text PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        freetype_text LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(debug_hud debug_hud/Main.cpp)
    target_link_libraries(debug_hud PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        debug_hud LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )
    loom_compile_shaders(
        debug_hud LOOM_DEBUG_HUD_SCENE_SHADER_DIR
        debug_hud/shaders/scene.vert
        debug_hud/shaders/scene.frag
    )

    add_executable(text_layout text_layout/Main.cpp)
    target_link_libraries(text_layout PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        text_layout LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(text_sdf text_sdf/Main.cpp)
    target_link_libraries(text_sdf PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        text_sdf LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text_sdf.frag
    )

    add_executable(ui_overlay ui_overlay/Main.cpp)
    target_link_libraries(
        ui_overlay PRIVATE loom::loom loom::importer loom::text loom::ui)

    add_executable(ui_widgets ui_widgets/Main.cpp)
    target_link_libraries(
        ui_widgets PRIVATE loom::loom loom::importer loom::text loom::ui)

    add_executable(mouse_control mouse_control/Main.cpp)
    target_link_libraries(mouse_control PRIVATE loom::loom)
    loom_compile_shaders(
        mouse_control LOOM_MOUSE_SHADER_DIR
        mouse_control/shaders/cube.vert
        mouse_control/shaders/cube.frag
    )

    add_executable(shadow_map shadow_map/Main.cpp)
    target_link_libraries(shadow_map PRIVATE loom::loom)
    loom_compile_shaders(
        shadow_map LOOM_SHADOW_SHADER_DIR
        shadow_map/shaders/shadow.vert
        shadow_map/shaders/shadow.frag
        shadow_map/shaders/scene.vert
        shadow_map/shaders/scene.frag
    )

    add_executable(pbr_material pbr_material/Main.cpp)
    target_link_libraries(pbr_material PRIVATE loom::loom)
    loom_compile_shaders(
        pbr_material LOOM_PBR_SHADER_DIR
        pbr_material/shaders/pbr.vert
        pbr_material/shaders/pbr.frag
    )

    add_executable(ibl_pbr ibl_pbr/Main.cpp)
    target_link_libraries(ibl_pbr PRIVATE loom::loom loom::importer)
    loom_compile_shaders(
        ibl_pbr LOOM_IBL_SHADER_DIR
        ibl_pbr/shaders/pbr.vert
        ibl_pbr/shaders/pbr.frag
        ibl_pbr/shaders/environment.vert
        ibl_pbr/shaders/environment.frag
    )

    add_executable(text_3d text_3d/Main.cpp)
    target_link_libraries(text_3d PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        text_3d LOOM_TEXT3D_SHADER_DIR
        text_3d/shaders/text3d.vert
        text_3d/shaders/text3d.frag
        text_3d/shaders/cube.vert
        text_3d/shaders/cube.frag
    )

    add_executable(skinned_animation skinned_animation/Main.cpp)
    target_link_libraries(
        skinned_animation PRIVATE loom::loom loom::importer
    )
    loom_compile_shaders(
        skinned_animation LOOM_SKIN_SHADER_DIR
        skinned_animation/shaders/skin.vert
        skinned_animation/shaders/skin.frag
    )

    add_executable(instanced_skinning instanced_skinning/Main.cpp)
    target_link_libraries(
        instanced_skinning PRIVATE loom::loom loom::importer loom::text
                                   Vulkan::Vulkan
    )
    loom_compile_shaders(
        instanced_skinning LOOM_INSTANCED_SKIN_SHADER_DIR
        instanced_skinning/shaders/skin.vert
        instanced_skinning/shaders/skin.frag
    )
    loom_compile_shaders(
        instanced_skinning LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(animation_blending animation_blending/Main.cpp)
    target_link_libraries(
        animation_blending PRIVATE loom::loom loom::importer
    )
    loom_compile_shaders(
        animation_blending LOOM_BLEND_SHADER_DIR
        skinned_animation/shaders/skin.vert
        skinned_animation/shaders/skin.frag
    )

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
        point_lights/shaders/lit.vert
        point_lights/shaders/lit.frag
        point_lights/shaders/marker.vert
        point_lights/shaders/marker.frag
    )
    loom_compile_shaders(
        point_lights LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(gltf_materials gltf_materials/Main.cpp)
    target_link_libraries(
        gltf_materials PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        gltf_materials LOOM_GLTF_MATERIALS_SHADER_DIR
        gltf_materials/shaders/material.vert
        gltf_materials/shaders/material.frag
    )
    loom_compile_shaders(
        gltf_materials LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(gltf_scene gltf_scene/Main.cpp)
    target_link_libraries(
        gltf_scene PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        gltf_scene LOOM_GLTF_SCENE_SHADER_DIR
        gltf_scene/shaders/scene.vert
        gltf_scene/shaders/scene.frag
    )
    loom_compile_shaders(
        gltf_scene LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(cascaded_shadow cascaded_shadow/Main.cpp)
    target_link_libraries(
        cascaded_shadow PRIVATE loom::loom loom::text
    )
    loom_compile_shaders(
        cascaded_shadow LOOM_CASCADE_SHADER_DIR
        cascaded_shadow/shaders/shadow.vert
        cascaded_shadow/shaders/shadow.frag
        cascaded_shadow/shaders/scene.vert
        cascaded_shadow/shaders/scene.frag
    )
    loom_compile_shaders(
        cascaded_shadow LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(bloom bloom/Main.cpp)
    target_link_libraries(
        bloom PRIVATE loom::loom loom::importer loom::effex loom::text
    )
    loom_compile_shaders(
        bloom LOOM_BLOOM_SHADER_DIR
        bloom/shaders/scene.vert
        bloom/shaders/scene.frag
        bloom/shaders/fullscreen.vert
        bloom/shaders/bright.frag
        bloom/shaders/blur.frag
        bloom/shaders/composite.frag
    )
    loom_compile_shaders(
        bloom LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(ssao ssao/Main.cpp)
    target_link_libraries(ssao PRIVATE loom::loom loom::importer loom::effex loom::text)
    loom_compile_shaders(
        ssao LOOM_SSAO_SHADER_DIR
        ssao/shaders/scene.vert
        ssao/shaders/scene.frag
        ssao/shaders/fullscreen.vert
        ssao/shaders/ssao.frag
        ssao/shaders/composite.frag
    )
    loom_compile_shaders(
        ssao LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(depth_of_field depth_of_field/Main.cpp)
    target_link_libraries(
        depth_of_field PRIVATE loom::loom loom::importer loom::effex loom::text
    )
    loom_compile_shaders(
        depth_of_field LOOM_DOF_SHADER_DIR
        ssao/shaders/scene.vert
        ssao/shaders/scene.frag
        depth_of_field/shaders/fullscreen.vert
        depth_of_field/shaders/dof.frag
    )
    loom_compile_shaders(
        depth_of_field LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(msaa msaa/Main.cpp)
    target_link_libraries(msaa PRIVATE loom::loom loom::importer loom::effex loom::text)
    loom_compile_shaders(
        msaa LOOM_MSAA_SHADER_DIR
        fxaa/shaders/scene.vert
        fxaa/shaders/scene.frag
        msaa/shaders/fullscreen.vert
        msaa/shaders/resolve.frag
    )
    loom_compile_shaders(
        msaa LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(volumetric_fog volumetric_fog/Main.cpp)
    target_link_libraries(
        volumetric_fog PRIVATE loom::loom loom::importer loom::effex
                              loom::text
    )
    loom_compile_shaders(
        volumetric_fog LOOM_FOG_SHADER_DIR
        ssao/shaders/scene.vert
        ssao/shaders/scene.frag
        volumetric_fog/shaders/fullscreen.vert
        volumetric_fog/shaders/fog.frag
    )
    loom_compile_shaders(
        volumetric_fog LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(god_rays god_rays/Main.cpp)
    target_link_libraries(
        god_rays PRIVATE loom::loom loom::importer loom::effex loom::text
    )
    loom_compile_shaders(
        god_rays LOOM_RAYS_SHADER_DIR
        ssao/shaders/scene.vert
        ssao/shaders/scene.frag
        god_rays/shaders/fullscreen.vert
        god_rays/shaders/rays.frag
    )
    loom_compile_shaders(
        god_rays LOOM_TEXT_SHADER_DIR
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

    add_executable(gpu_profiler gpu_profiler/Main.cpp)
    target_link_libraries(gpu_profiler PRIVATE loom::loom loom::text)
    loom_compile_shaders(
        gpu_profiler LOOM_PROFILER_SHADER_DIR
        gpu_profiler/shaders/work.comp
    )
    loom_compile_shaders(
        gpu_profiler LOOM_PROFILER_SCENE_SHADER_DIR
        debug_hud/shaders/scene.vert
        debug_hud/shaders/scene.frag
    )
    loom_compile_shaders(
        gpu_profiler LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(gpu_particles gpu_particles/Main.cpp)
    target_link_libraries(
        gpu_particles PRIVATE loom::loom loom::text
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

    add_executable(shader_hot_reload shader_hot_reload/Main.cpp)
    target_link_libraries(
        shader_hot_reload PRIVATE loom::loom loom::importer loom::effex
                                   loom::text
    )
    loom_compile_shaders(
        shader_hot_reload LOOM_HOT_SHADER_DIR
        shader_hot_reload/shaders/fullscreen.vert
        shader_hot_reload/shaders/hot.frag
    )
    loom_compile_shaders(
        shader_hot_reload LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(manipulator_demo manipulator_demo/Main.cpp)
    target_link_libraries(
        manipulator_demo PRIVATE
        loom::manipulator loom::scene loom::input loom::world loom::text
    )
    loom_compile_shaders(
        manipulator_demo LOOM_MANIPULATOR_SHADER_DIR
        manipulator_demo/shaders/object.vert
        manipulator_demo/shaders/object.frag
    )
    loom_compile_shaders(
        manipulator_demo LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(earth earth/Main.cpp)
    target_link_libraries(
        earth PRIVATE
        loom::loom loom::scene loom::world loom::manipulator loom::text)
    loom_compile_shaders(
        earth LOOM_EARTH_SHADER_DIR
        earth/shaders/earth.vert
        earth/shaders/earth.frag
    )
    loom_compile_shaders(
        earth LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )
    target_compile_definitions(
        shader_hot_reload PRIVATE
        "LOOM_HOT_SOURCE_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/shader_hot_reload/shaders/hot.frag\""
        "LOOM_GLSLANG_VALIDATOR=\"${LOOM_GLSLANG_VALIDATOR}\""
    )

    add_executable(fxaa fxaa/Main.cpp)
    target_link_libraries(fxaa PRIVATE loom::loom loom::importer loom::effex loom::text)
    loom_compile_shaders(
        fxaa LOOM_FXAA_SHADER_DIR
        fxaa/shaders/scene.vert
        fxaa/shaders/scene.frag
        fxaa/shaders/fullscreen.vert
        fxaa/shaders/fxaa.frag
    )
    loom_compile_shaders(
        fxaa LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(billboard billboard/Main.cpp)
    target_link_libraries(billboard PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        billboard LOOM_BILLBOARD_SHADER_DIR
        billboard/shaders/billboard.vert
        billboard/shaders/billboard.frag
    )
    loom_compile_shaders(
        billboard LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(terrain terrain/Main.cpp)
    target_link_libraries(terrain PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        terrain LOOM_TERRAIN_SHADER_DIR
        terrain/shaders/terrain.vert
        terrain/shaders/terrain.frag
    )
    loom_compile_shaders(
        terrain LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(water water/Main.cpp)
    target_link_libraries(water PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        water LOOM_WATER_SHADER_DIR
        water/shaders/water.vert
        water/shaders/water.frag
        water/shaders/scene.vert
        water/shaders/scene.frag
    )
    loom_compile_shaders(
        water LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(planar_reflection planar_reflection/Main.cpp)
    target_link_libraries(
        planar_reflection PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        planar_reflection LOOM_REFLECTION_SHADER_DIR
        planar_reflection/shaders/scene.vert
        planar_reflection/shaders/scene.frag
        planar_reflection/shaders/ground.vert
        planar_reflection/shaders/ground.frag
    )
    loom_compile_shaders(
        planar_reflection LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(dynamic_cubemap dynamic_cubemap/Main.cpp)
    target_link_libraries(
        dynamic_cubemap PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        dynamic_cubemap LOOM_CUBEMAP_SHADER_DIR
        dynamic_cubemap/shaders/scene.vert
        dynamic_cubemap/shaders/scene.frag
        dynamic_cubemap/shaders/reflect.vert
        dynamic_cubemap/shaders/reflect.frag
    )
    loom_compile_shaders(
        dynamic_cubemap LOOM_TEXT_SHADER_DIR
        common/shaders/text.vert
        common/shaders/text.frag
    )

    add_executable(mesh_lod mesh_lod/Main.cpp)
    target_link_libraries(mesh_lod PRIVATE loom::loom loom::importer loom::text)
    loom_compile_shaders(
        mesh_lod LOOM_LOD_SHADER_DIR
        mesh_lod/shaders/lod.vert
        mesh_lod/shaders/lod.frag
    )
    loom_compile_shaders(
        mesh_lod LOOM_TEXT_SHADER_DIR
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

    add_executable(geometry_gallery geometry_gallery/Main.cpp)
    target_link_libraries(
        geometry_gallery PRIVATE loom::loom loom::importer loom::text
    )
    loom_compile_shaders(
        geometry_gallery LOOM_GALLERY_SHADER_DIR
        geometry_gallery/shaders/geometry.vert
        geometry_gallery/shaders/geometry.frag
    )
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
    loom_glfw_window
    loom_window
)
if(LOOM_VULKAN_FOUND)
    list(APPEND loom_sample_targets
        hello_loom
        rotating_triangle
        tessellation_sample
        geometry_sample
        obj_model
        gltf_model
        textured_quad
        toon_model
        postprocess
        outline_model
        textured_model
        scene_benchmark
        instancing
        wireframe
        blend
        multi_pipeline
        custom_sampler
        multi_subpass
        deferred_lighting
        pipeline_cache
        render_diagnostics
        fullscreen_dpi
        input_attachment
        secondary_commands
        texel_buffer
        texture_array
        texture_ops
        skybox
        freetype_text
        debug_hud
        text_layout
        text_sdf
        ui_overlay
        ui_widgets
        mouse_control
        shadow_map
        pbr_material
        ibl_pbr
        text_3d
        skinned_animation
        instanced_skinning
        animation_blending
        gltf_scene
        normal_mapping
        point_lights
        gltf_materials
        cascaded_shadow
        bloom
        ssao
        fxaa
        depth_of_field
        msaa
        volumetric_fog
        god_rays
        tiled_light_culling
        gpu_profiler
        gpu_particles
        shader_hot_reload
        manipulator_demo
        earth
        billboard
        terrain
        water
        planar_reflection
        dynamic_cubemap
        mesh_lod
        geometry_gallery
        morph_target
        multiview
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


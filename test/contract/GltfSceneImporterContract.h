#pragma once

#include <gtest/gtest.h>

#include <loom/import/Import.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string gltfSceneAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(GltfSceneImporter, MissingFileReturnsNotFound) {
    auto result = loom::importGltfScene(gltfSceneAsset("missing.glb"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::ImportErrorCode::FileNotFound);
}

TEST(GltfSceneImporter, ImportsMaterialTexturesAndTangents) {
    auto result = loom::importGltfScene(
        gltfSceneAsset("material_triangle.glb"));
    ASSERT_TRUE(result);

    EXPECT_EQ(result->mesh.indices.size(), 3u);
    EXPECT_EQ(result->mesh.layout.stride, 48u);
    ASSERT_EQ(result->mesh.layout.attributes.size(), 4u);
    EXPECT_EQ(result->mesh.layout.attributes[3].location, 3u);
    EXPECT_EQ(result->mesh.layout.attributes[3].format,
              loom::VertexFormat::FLOAT4);

    ASSERT_EQ(result->primitives.size(), 1u);
    EXPECT_EQ(result->primitives[0].first_index, 0u);
    EXPECT_EQ(result->primitives[0].index_count, 3u);
    EXPECT_EQ(result->primitives[0].material, 0);

    ASSERT_EQ(result->materials.size(), 1u);
    const loom::GltfMaterial& material = result->materials[0];
    EXPECT_EQ(material.name, "Painted");
    EXPECT_EQ(material.base_color_factor, glm::vec4(0.5f, 0.6f, 0.7f, 0.8f));
    EXPECT_FLOAT_EQ(material.metallic_factor, 0.25f);
    EXPECT_FLOAT_EQ(material.roughness_factor, 0.75f);
    EXPECT_EQ(material.emissive_factor, glm::vec3(0.1f, 0.2f, 0.3f));
    EXPECT_EQ(material.base_color_texture.texture, 0);
    EXPECT_EQ(material.base_color_texture.texcoord, 0);
    EXPECT_EQ(material.metallic_roughness_texture.texture, -1);
    EXPECT_EQ(material.normal_texture.texture, 0);
    EXPECT_FLOAT_EQ(material.normal_texture.scale, 0.5f);
    EXPECT_EQ(material.occlusion_texture.texture, 0);
    EXPECT_FLOAT_EQ(material.occlusion_texture.scale, 0.4f);
    EXPECT_EQ(material.emissive_texture.texture, 0);
    EXPECT_TRUE(material.double_sided);
    EXPECT_EQ(material.alpha_mode, loom::GltfAlphaMode::Mask);
    EXPECT_FLOAT_EQ(material.alpha_cutoff, 0.3f);

    ASSERT_EQ(result->textures.size(), 1u);
    EXPECT_EQ(result->textures[0].image, 0);
    EXPECT_EQ(result->textures[0].sampler, 0);
    ASSERT_EQ(result->samplers.size(), 1u);
    EXPECT_EQ(result->samplers[0].address_u, loom::AddressMode::ClampToEdge);
    EXPECT_EQ(result->samplers[0].address_v,
              loom::AddressMode::MirroredRepeat);
    EXPECT_EQ(result->samplers[0].mag_filter,
              loom::FilterMode::Linear);

    ASSERT_EQ(result->images.size(), 1u);
    EXPECT_EQ(result->images[0].width, 2u);
    EXPECT_EQ(result->images[0].height, 2u);
    EXPECT_EQ(result->images[0].pixels.size(), 16u);

    ASSERT_TRUE(result->mesh.validate());
}

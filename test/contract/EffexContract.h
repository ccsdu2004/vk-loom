#pragma once

#include <gtest/gtest.h>

#include <loom_ext/effex/Effex.h>

#include <glm/glm.hpp>

#ifdef LOOM_TEST_HAS_VULKAN
#include <loom/Loom.h>
#endif

TEST(ExtensionLibraries, EffexFullscreenQuadAndSamplers) {
    const loom::MeshData quad = loom::effex::fullscreenQuad();
    EXPECT_EQ(quad.indices.size(), 6u);
    EXPECT_EQ(quad.layout.stride, 20u);
    const loom::SamplerDesc sampler = loom::effex::linearClampSampler();
    EXPECT_EQ(sampler.address_u, loom::AddressMode::ClampToEdge);
    EXPECT_EQ(sampler.min_filter, loom::FilterMode::Linear);
}

TEST(ExtensionLibraries, EffexParticleSystemEmitsAndUpdates) {
    loom::effex::particles::ParticleBuilder builder;
    builder.setBurstCount(8)
        .addPointPositionInitializer(glm::vec3(0.0f))
        .addFixedLifetimeInitializer(2.0f)
        .addFixedSpeedInitializer(glm::vec3(0.0f, 1.0f, 0.0f))
        .addGravityAffector(glm::vec3(0.0f, -9.8f, 0.0f))
        .addFixedColorInitializer(glm::vec4(1.0f));

    auto system = builder.build();
    system.emitOnce(8);
    ASSERT_EQ(system.particles().size(), 8u);
    system.update(0.5f);
    ASSERT_EQ(system.particles().size(), 8u);
    EXPECT_LT(system.particles().front().velocity.y, 0.0f);
    system.update(2.0f);
    EXPECT_TRUE(system.particles().empty());
    EXPECT_TRUE(system.finished());
}

#ifdef LOOM_TEST_HAS_VULKAN
TEST(EffexContract, ParticleRendererUploadsBillboards) {
    auto renderer =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }

    loom::effex::particles::ParticleBuilder builder;
    builder.setBurstCount(4)
        .addPointPositionInitializer(glm::vec3(0.0f))
        .addFixedLifetimeInitializer(1.0f)
        .addFixedColorInitializer(glm::vec4(1.0f));
    auto system = builder.build();
    system.emitOnce(4);

    loom::effex::particles::ParticleRendererOptions options;
    options.shader_dir = LOOM_TEST_PARTICLE_SHADER_DIR;
    options.max_particles = 16;
    auto renderer_result =
        loom::effex::particles::ParticleRenderer::create(*renderer, options);
    ASSERT_TRUE(renderer_result);

    loom::effex::particles::ParticleRenderParams params;
    params.view_projection = glm::mat4(1.0f);
    params.camera_position = glm::vec3(0.0f, 0.0f, 5.0f);
    auto stats = renderer_result->update(*renderer, system, params);
    ASSERT_TRUE(stats);
    EXPECT_EQ(stats->particle_count, 4u);
    EXPECT_EQ(stats->vertex_count, 24u);
    EXPECT_EQ(stats->dropped_particles, 0u);
}
#endif  // LOOM_TEST_HAS_VULKAN

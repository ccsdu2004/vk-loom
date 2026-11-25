#pragma once

#include <gtest/gtest.h>

#include <loom_ext/effex/Effex.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>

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

    const loom::effex::FullscreenEffectDesc desc;
    EXPECT_FALSE(desc.requires_depth);
    EXPECT_FALSE(desc.depth_test);
    EXPECT_FALSE(desc.depth_write);
    EXPECT_EQ(desc.cull_mode, loom::CullMode::None);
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

TEST(EffexContract, ThreeDimensionalEmittersRespectShapes) {
    loom::effex::particles::ParticleBuilder sphere_builder;
    sphere_builder.setBurstCount(32)
        .addSphereSurfacePositionInitializer(glm::vec3(1.0f, 2.0f, 3.0f),
                                             2.0f)
        .addFixedLifetimeInitializer(1.0f);
    auto sphere = sphere_builder.build();
    sphere.emitOnce(32);
    for (const auto& particle : sphere.particles()) {
        EXPECT_NEAR(glm::distance(particle.position,
                                  glm::vec3(1.0f, 2.0f, 3.0f)),
                    2.0f, 0.0001f);
    }

    loom::effex::particles::ParticleBuilder disc_builder;
    disc_builder.setBurstCount(32)
        .addDiscPositionInitializer(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                                    3.0f)
        .addFixedLifetimeInitializer(1.0f);
    auto disc = disc_builder.build();
    disc.emitOnce(32);
    for (const auto& particle : disc.particles()) {
        EXPECT_NEAR(particle.position.y, 0.0f, 0.0001f);
        EXPECT_LE(glm::length(particle.position), 3.0001f);
    }

    loom::effex::particles::ParticleBuilder cone_builder;
    cone_builder.setBurstCount(32)
        .addConePositionInitializer(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                                    2.0f, 1.0f)
        .addFixedLifetimeInitializer(1.0f);
    auto cone = cone_builder.build();
    cone.emitOnce(32);
    for (const auto& particle : cone.particles()) {
        EXPECT_GE(particle.position.y, -0.0001f);
        EXPECT_LE(particle.position.y, 2.0001f);
        const float allowed_radius =
            1.0f - std::clamp(particle.position.y * 0.5f, 0.0f, 1.0f);
        EXPECT_LE(glm::length(glm::vec3(particle.position.x, 0.0f,
                                        particle.position.z)),
                  allowed_radius + 0.0001f);
    }

    loom::effex::particles::ParticleBuilder cylinder_builder;
    cylinder_builder.setBurstCount(32)
        .addCylinderPositionInitializer(glm::vec3(0.0f),
                                        glm::vec3(0.0f, 1.0f, 0.0f), 2.0f,
                                        3.0f)
        .addFixedLifetimeInitializer(1.0f);
    auto cylinder = cylinder_builder.build();
    cylinder.emitOnce(32);
    for (const auto& particle : cylinder.particles()) {
        EXPECT_GE(particle.position.y, -0.0001f);
        EXPECT_LE(particle.position.y, 3.0001f);
        EXPECT_LE(glm::length(glm::vec3(particle.position.x, 0.0f,
                                        particle.position.z)),
                  2.0001f);
    }
}

TEST(EffexContract, ThreeDimensionalAffectorsChangeMotion) {
    loom::effex::particles::ParticleBuilder drag_builder;
    drag_builder.setBurstCount(1)
        .addPointPositionInitializer(glm::vec3(0.0f))
        .addFixedSpeedInitializer(glm::vec3(10.0f, 0.0f, 0.0f))
        .addFixedLifetimeInitializer(10.0f)
        .addDragAffector(4.0f);
    auto drag = drag_builder.build();
    drag.emitOnce(1);
    drag.update(0.25f);
    ASSERT_EQ(drag.particles().size(), 1u);
    EXPECT_LT(glm::length(drag.particles().front().velocity), 10.0f);

    loom::effex::particles::ParticleBuilder collision_builder;
    collision_builder.setBurstCount(1)
        .addPointPositionInitializer(glm::vec3(0.0f, -1.0f, 0.0f))
        .addFixedSpeedInitializer(glm::vec3(0.0f, -5.0f, 0.0f))
        .addFixedLifetimeInitializer(10.0f)
        .addGroundCollisionAffector(0.0f, 0.5f, 1.0f);
    auto collision = collision_builder.build();
    collision.emitOnce(1);
    collision.update(0.1f);
    ASSERT_EQ(collision.particles().size(), 1u);
    EXPECT_GE(collision.particles().front().position.y, -0.0001f);
    EXPECT_GT(collision.particles().front().velocity.y, 0.0f);

    loom::effex::particles::ParticleBuilder vortex_builder;
    vortex_builder.setBurstCount(1)
        .addPointPositionInitializer(glm::vec3(1.0f, 0.0f, 0.0f))
        .addFixedLifetimeInitializer(10.0f)
        .addVortexAffector(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f),
                           1.0f, 5.0f);
    auto vortex = vortex_builder.build();
    vortex.emitOnce(1);
    vortex.update(0.1f);
    ASSERT_EQ(vortex.particles().size(), 1u);
    EXPECT_GT(vortex.particles().front().velocity.y, 0.0f);
}

TEST(EffexContract, ParticleEmitterAppliesSpawnTransform) {
    loom::effex::particles::ParticleBuilder builder;
    builder.setBurstCount(1)
        .addPointPositionInitializer(glm::vec3(1.0f, 0.0f, 0.0f))
        .addFixedSpeedInitializer(glm::vec3(1.0f, 0.0f, 0.0f))
        .addFixedLifetimeInitializer(10.0f);
    auto system = builder.build();

    loom::effex::particles::ParticleEmitter emitter(std::move(system));
    emitter.setPosition(glm::vec3(0.0f, 2.0f, 0.0f));
    emitter.emit(1);
    ASSERT_EQ(emitter.particles().size(), 1u);
    EXPECT_FLOAT_EQ(emitter.particles().front().position.x, 1.0f);
    EXPECT_FLOAT_EQ(emitter.particles().front().position.y, 2.0f);
    EXPECT_FLOAT_EQ(emitter.particles().front().velocity.x, 1.0f);

    emitter.setEnabled(false);
    emitter.update(1.0f);
    EXPECT_FLOAT_EQ(emitter.particles().front().position.x, 1.0f);
    EXPECT_FLOAT_EQ(emitter.particles().front().position.y, 2.0f);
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

TEST(EffexContract, ParticleEffectUpdatesAndRenders) {
    auto renderer =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }

    loom::effex::particles::ParticleBuilder builder;
    builder.setBurstCount(2)
        .addPointPositionInitializer(glm::vec3(0.0f))
        .addFixedSpeedInitializer(glm::vec3(0.0f, 1.0f, 0.0f))
        .addFixedLifetimeInitializer(1.0f);
    auto system = builder.build();
    system.emitOnce(2);

    loom::effex::particles::ParticleRendererOptions options;
    options.shader_dir = LOOM_TEST_PARTICLE_SHADER_DIR;
    options.max_particles = 8;
    auto effect = loom::effex::particles::ParticleEffect::create(
        *renderer, std::move(system), options);
    ASSERT_TRUE(effect);
    effect->update(0.25f);
    EXPECT_EQ(effect->system().particles().size(), 2u);
    EXPECT_GT(effect->system().particles().front().position.y, 0.0f);

    loom::effex::particles::ParticleRenderParams params;
    params.view_projection = glm::mat4(1.0f);
    auto stats = effect->render(*renderer, params);
    ASSERT_TRUE(stats);
    EXPECT_EQ(stats->vertex_count, 12u);

    loom::effex::particles::ParticleEffectRegistry registry;
    registry.add("sparks", std::move(*effect));
    EXPECT_EQ(registry.size(), 1u);
    EXPECT_NE(registry.find("sparks"), nullptr);
    registry.update(0.1f);
    auto registered_stats = registry.render(*renderer, params);
    ASSERT_TRUE(registered_stats);
    EXPECT_EQ(registered_stats->particle_count, 2u);
    EXPECT_EQ(registered_stats->vertex_count, 12u);
    EXPECT_TRUE(registry.remove("sparks"));
    EXPECT_TRUE(registry.empty());
}
#endif  // LOOM_TEST_HAS_VULKAN

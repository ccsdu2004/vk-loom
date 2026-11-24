#pragma once

#include <gtest/gtest.h>

#include <loom_ext/effex/Effex.h>

#include <glm/glm.hpp>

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

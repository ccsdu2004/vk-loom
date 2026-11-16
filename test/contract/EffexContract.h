#pragma once

#include <gtest/gtest.h>

#include <loom_ext/effex/PostProcess.h>

TEST(ExtensionLibraries, EffexFullscreenQuadAndSamplers) {
    const loom::MeshData quad = loom::effex::fullscreenQuad();
    EXPECT_EQ(quad.indices.size(), 6u);
    EXPECT_EQ(quad.layout.stride, 20u);
    const loom::SamplerDesc sampler = loom::effex::linearClampSampler();
    EXPECT_EQ(sampler.address_u, loom::AddressMode::ClampToEdge);
    EXPECT_EQ(sampler.min_filter, loom::FilterMode::Linear);
}

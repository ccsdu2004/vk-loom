#pragma once

#include <gtest/gtest.h>

#include <loom/Material.h>
#include <loom/internal/ResourceFactory.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <variant>

namespace {

loom::MaterialDesc makeValidDesc() {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    return desc;
}

}  // namespace

TEST(Material, SetTextureRejectsUndeclaredBinding) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);

    auto result = (*material)->setTexture(0, loom::TextureHandle{});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, SetUniformRejectsUndeclaredBinding) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);

    std::byte data[16]{};
    auto result = (*material)->setUniform(0, std::span<const std::byte>(data));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, SetTextureRecordsBinding) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.image_views.push_back({2});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    auto result = (*material)->setTexture(2, loom::TextureHandle{});
    ASSERT_TRUE(result);

    auto bindings = (*material)->bindings();
    ASSERT_EQ(bindings.size(), 1u);
    EXPECT_EQ(bindings[0].binding, 2u);
    EXPECT_TRUE(std::holds_alternative<loom::TextureHandle>(bindings[0].resource));
    EXPECT_TRUE(bindings[0].uniform_data.empty());
}

TEST(Material, SetUniformRejectsWrongSize) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.uniform_buffers.push_back({1, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    std::byte data[8]{};
    auto result = (*material)->setUniform(1, std::span<const std::byte>(data));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code,
              loom::Error::Code::InvalidMaterialUniformSize);
}

TEST(Material, SetUniformCopiesData) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.uniform_buffers.push_back({1, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    std::byte data[16];
    data[0] = std::byte{0x7f};
    auto result = (*material)->setUniform(1, std::span<const std::byte>(data));
    ASSERT_TRUE(result);

    std::fill(std::begin(data), std::end(data), std::byte{0});

    auto bindings = (*material)->bindings();
    ASSERT_EQ(bindings.size(), 1u);
    EXPECT_EQ(bindings[0].binding, 1u);
    ASSERT_EQ(bindings[0].uniform_data.size(), 16u);
    EXPECT_EQ(bindings[0].uniform_data[0], std::byte{0x7f});
}

TEST(Material, PipelineDefaultsEmpty) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);
    EXPECT_FALSE((*material)->pipeline());
}

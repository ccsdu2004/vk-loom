#pragma once

#include <gtest/gtest.h>

#include <loom/BufferView.h>
#include <loom/Material.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>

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

TEST(Material, BindingsReturnsStableCopy) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.image_views.push_back({2});
    desc.uniform_buffers.push_back({1, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    loom::Texture first("first");
    loom::Texture second("second");
    loom::BorrowedResource<loom::Texture> first_borrowed(&first);
    loom::BorrowedResource<loom::Texture> second_borrowed(&second);
    const loom::TextureHandle first_handle(first_borrowed);
    const loom::TextureHandle second_handle(second_borrowed);

    ASSERT_TRUE((*material)->setTexture(2, first_handle));
    std::byte data[16]{};
    data[0] = std::byte{0x11};
    ASSERT_TRUE((*material)->setUniform(
        1, std::span<const std::byte>(data)));

    const auto copy = (*material)->bindings();

    ASSERT_TRUE((*material)->setTexture(2, second_handle));
    data[0] = std::byte{0x22};
    ASSERT_TRUE((*material)->setUniform(
        1, std::span<const std::byte>(data)));

    bool found_texture = false;
    bool found_uniform = false;
    for (const loom::Material::Binding& binding : copy) {
        if (binding.binding == 2 &&
            std::holds_alternative<loom::TextureHandle>(binding.resource)) {
            found_texture = true;
            EXPECT_EQ(std::get<loom::TextureHandle>(binding.resource).get(),
                      &first);
        }
        if (binding.binding == 1) {
            found_uniform = true;
            ASSERT_EQ(binding.uniform_data.size(), 16u);
            EXPECT_EQ(binding.uniform_data[0], std::byte{0x11});
        }
    }
    EXPECT_TRUE(found_texture);
    EXPECT_TRUE(found_uniform);
}

TEST(Material, PushConstantDataReturnsStableCopy) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.push_constants.push_back({0, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    std::byte data[16]{};
    data[0] = std::byte{0x33};
    ASSERT_TRUE((*material)->setPushConstants(
        std::span<const std::byte>(data)));

    const auto copy = (*material)->pushConstantData();

    data[0] = std::byte{0x44};
    ASSERT_TRUE((*material)->setPushConstants(
        std::span<const std::byte>(data)));

    ASSERT_EQ(copy.size(), 16u);
    EXPECT_EQ(copy[0], std::byte{0x33});
}

TEST(Material, SetStorageRejectsUndeclaredBinding) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);

    loom::Buffer buffer("storage");
    loom::BorrowedResource<loom::Buffer> borrowed(&buffer);
    loom::BufferHandle handle(borrowed);

    auto result = (*material)->setStorage(0, handle);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, SetStorageRecordsBufferBinding) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.storage_buffers.push_back({3});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    loom::Buffer buffer("storage");
    loom::BorrowedResource<loom::Buffer> borrowed(&buffer);
    loom::BufferHandle handle(borrowed);

    auto result = (*material)->setStorage(3, handle);
    ASSERT_TRUE(result);

    auto bindings = (*material)->bindings();
    ASSERT_EQ(bindings.size(), 1u);
    EXPECT_EQ(bindings[0].binding, 3u);
    ASSERT_TRUE(std::holds_alternative<loom::BufferHandle>(bindings[0].resource));
    EXPECT_EQ(std::get<loom::BufferHandle>(bindings[0].resource).get(), &buffer);
    EXPECT_TRUE(bindings[0].uniform_data.empty());
}

TEST(Material, PushConstantsRequireDeclaredRange) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);

    std::byte data[16]{};
    auto result =
        (*material)->setPushConstants(std::span<const std::byte>(data));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, PushConstantsCopyAndValidateSize) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.push_constants.push_back({0, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    std::byte data[16];
    data[0] = std::byte{0x3c};
    auto result =
        (*material)->setPushConstants(std::span<const std::byte>(data));
    ASSERT_TRUE(result);
    std::fill(std::begin(data), std::end(data), std::byte{0});

    const auto stored = (*material)->pushConstantData();
    ASSERT_EQ(stored.size(), 16u);
    EXPECT_EQ(stored[0], std::byte{0x3c});

    std::byte too_large[32]{};
    auto rejected = (*material)->setPushConstants(
        std::span<const std::byte>(too_large));
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code,
              loom::Error::Code::InvalidMaterialUniformSize);
}

TEST(Material, DeclaresUniformReflectsDescriptor) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.uniform_buffers.push_back({1, 16});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    EXPECT_TRUE((*material)->declaresUniform(1));
    EXPECT_FALSE((*material)->declaresUniform(2));
}

TEST(Material, PipelineDefaultsEmpty) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);
    EXPECT_FALSE((*material)->pipeline());
}

TEST(Material, SetBufferViewRejectsUndeclaredBinding) {
    auto material = loom::detail::ResourceFactory::makeMaterial(makeValidDesc());
    ASSERT_TRUE(material);

    loom::BufferView view("view");
    loom::BorrowedResource<loom::BufferView> borrowed(&view);
    loom::BufferViewHandle handle(borrowed);

    auto result = (*material)->setBufferView(0, handle);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, SetStorageImagesRejectsMultipleForNonRuntimeBinding) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.storage_images.push_back({.binding = 0});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    loom::Texture first("first");
    loom::Texture second("second");
    loom::BorrowedResource<loom::Texture> first_borrowed(&first);
    loom::BorrowedResource<loom::Texture> second_borrowed(&second);
    const loom::TextureHandle handles[2] = {
        loom::TextureHandle(first_borrowed),
        loom::TextureHandle(second_borrowed)};

    auto result = (*material)->setStorageImages(
        0, std::span<const loom::TextureHandle>(handles));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, RuntimeArrayTexturesRequireSupportForMultiple) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.image_views.push_back({.binding = 0,
                                .descriptor_count = 1,
                                .runtime_array = true,
                                .max_descriptors = 4});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    loom::Texture first("first");
    loom::Texture second("second");
    loom::BorrowedResource<loom::Texture> first_borrowed(&first);
    loom::BorrowedResource<loom::Texture> second_borrowed(&second);
    const loom::TextureHandle handles[2] = {
        loom::TextureHandle(first_borrowed),
        loom::TextureHandle(second_borrowed)};

    auto result = (*material)->setTextures(
        0, std::span<const loom::TextureHandle>(handles));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(Material, SetBufferViewRecordsTexelBinding) {
    loom::MaterialDesc desc = makeValidDesc();
    desc.uniform_texel_buffers.push_back(
        {4, loom::TextureFormat::RGBA32_FLOAT});
    auto material = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material);

    loom::BufferView view("view");
    loom::BorrowedResource<loom::BufferView> borrowed(&view);
    loom::BufferViewHandle handle(borrowed);

    auto result = (*material)->setBufferView(4, handle);
    ASSERT_TRUE(result);

    auto bindings = (*material)->bindings();
    ASSERT_EQ(bindings.size(), 1u);
    EXPECT_EQ(bindings[0].binding, 4u);
    EXPECT_EQ(bindings[0].buffer_view.get(), &view);
}

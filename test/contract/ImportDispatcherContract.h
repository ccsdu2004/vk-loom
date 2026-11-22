#pragma once

#include <gtest/gtest.h>

#include <loom/import/Image.h>
#include <loom/import/Import.h>
#include <loom/import/Ktx.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string importDispatcherAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

std::filesystem::path importDispatcherTempPath(const char* name) {
    std::error_code error;
    std::filesystem::path directory =
        std::filesystem::temp_directory_path(error);
    if (error) {
        directory = std::filesystem::current_path();
    }
    return directory / name;
}

struct ImportDispatcherTempFile {
    std::filesystem::path path;

    explicit ImportDispatcherTempFile(std::filesystem::path value)
        : path(std::move(value)) {}
    ImportDispatcherTempFile(const ImportDispatcherTempFile&) = delete;
    ImportDispatcherTempFile& operator=(const ImportDispatcherTempFile&) =
        delete;

    ~ImportDispatcherTempFile() {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};

bool importDispatcherWrite(const std::filesystem::path& path,
                           const std::vector<unsigned char>& bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(file);
}

std::vector<unsigned char> importDispatcherRead(
    const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<unsigned char> bytes;
    if (!file) {
        return bytes;
    }
    char buffer[4096];
    while (file) {
        file.read(buffer, sizeof(buffer));
        const std::streamsize count = file.gcount();
        for (std::streamsize index = 0; index < count; ++index) {
            bytes.push_back(static_cast<unsigned char>(buffer[index]));
        }
    }
    return bytes;
}

}  // namespace

TEST(ImportDispatcher, DetectsObjFromExtension) {
    EXPECT_EQ(loom::detectImportFormat(importDispatcherAsset("quad.obj")),
              loom::ImportFormat::Obj);
}

TEST(ImportDispatcher, DetectsGlbFromMagic) {
    EXPECT_EQ(loom::detectImportFormat(importDispatcherAsset("triangle.glb")),
              loom::ImportFormat::Glb);
}

TEST(ImportDispatcher, DetectsKtxFromMagic) {
    EXPECT_EQ(loom::detectImportFormat(importDispatcherAsset("arrays.ktx")),
              loom::ImportFormat::Ktx);
}

TEST(ImportDispatcher, DetectsPngFromMagic) {
    const std::vector<unsigned char> png = {0x89, 'P', 'N', 'G',
                                            0x0D, 0x0A, 0x1A, 0x0A};
    ImportDispatcherTempFile file(
        importDispatcherTempPath("loom_import_dispatcher_png.bin"));
    ASSERT_TRUE(importDispatcherWrite(file.path, png));
    EXPECT_EQ(loom::detectImportFormat(file.path.string()),
              loom::ImportFormat::Png);
}

TEST(ImportDispatcher, DetectsPpmFromMagic) {
    EXPECT_EQ(loom::detectImportFormat(importDispatcherAsset("checker.ppm")),
              loom::ImportFormat::Ppm);
}

TEST(ImportDispatcher, DetectsUppercaseExtension) {
    EXPECT_EQ(loom::detectImportFormat("missing/quad.OBJ"),
              loom::ImportFormat::Obj);
    EXPECT_EQ(loom::detectImportFormat("missing/image.PNG"),
              loom::ImportFormat::Png);
}

TEST(ImportDispatcher, DetectsGltfJsonFromContent) {
    const std::string json = "{\"asset\":{\"version\":\"2.0\"}}";
    const std::vector<unsigned char> bytes(json.begin(), json.end());
    ImportDispatcherTempFile file(
        importDispatcherTempPath("loom_import_dispatcher_gltf.bin"));
    ASSERT_TRUE(importDispatcherWrite(file.path, bytes));
    EXPECT_EQ(loom::detectImportFormat(file.path.string()),
              loom::ImportFormat::Gltf);
}

TEST(ImportDispatcher, DetectsUnknownFormat) {
    EXPECT_EQ(loom::detectImportFormat(importDispatcherAsset("triangle.bin")),
              loom::ImportFormat::Unknown);
}

TEST(ImportDispatcher, ImportsObjMesh) {
    auto mesh = loom::importMesh(importDispatcherAsset("quad.obj"));
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_EQ(mesh->indices.size(), 6u);
    EXPECT_FALSE(mesh->vertex_data.empty());
    ASSERT_TRUE(mesh->validate());
}

TEST(ImportDispatcher, ImportsGlbMesh) {
    auto mesh = loom::importMesh(importDispatcherAsset("triangle.glb"));
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_EQ(mesh->indices.size(), 3u);
    EXPECT_NEAR(mesh->local_bounds.min.y, 1.0f, 1e-5f);
    EXPECT_NEAR(mesh->local_bounds.max.y, 2.0f, 1e-5f);
    ASSERT_TRUE(mesh->validate());
}

TEST(ImportDispatcher, MapsMeshOptions) {
    loom::MeshImportOptions obj_options;
    obj_options.import_texcoords = true;
    auto obj = loom::importMesh(importDispatcherAsset("quad_uv.obj"),
                                obj_options);
    ASSERT_TRUE(obj) << obj.error().message;
    EXPECT_EQ(obj->layout.attributes.size(), 3u);

    loom::MeshImportOptions gltf_options;
    gltf_options.apply_node_transforms = false;
    auto gltf =
        loom::importMesh(importDispatcherAsset("triangle.glb"), gltf_options);
    ASSERT_TRUE(gltf) << gltf.error().message;
    EXPECT_NEAR(gltf->local_bounds.min.y, 0.0f, 1e-5f);
    EXPECT_NEAR(gltf->local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(ImportDispatcher, ImportTextureDispatchesKtx) {
    auto image = loom::importTexture(importDispatcherAsset("arrays.ktx"));
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->desc.format, loom::TextureFormat::RGBA8_UNORM);
    EXPECT_EQ(image->desc.width, 4u);
    EXPECT_EQ(image->desc.height, 4u);
    EXPECT_EQ(image->desc.mip_levels, 3u);
    EXPECT_EQ(image->desc.array_layers, 2u);
    EXPECT_EQ(image->pixels.size(), 4u * 4u * 4u * 2u);
}

TEST(ImportDispatcher, MagicOverridesExtension) {
    const std::vector<unsigned char> glb =
        importDispatcherRead(importDispatcherAsset("triangle.glb"));
    ASSERT_FALSE(glb.empty());
    ImportDispatcherTempFile file(
        importDispatcherTempPath("loom_import_dispatcher_mismatch.png"));
    ASSERT_TRUE(importDispatcherWrite(file.path, glb));

    EXPECT_EQ(loom::detectImportFormat(file.path.string()),
              loom::ImportFormat::Glb);
    auto mesh = loom::importMesh(file.path.string());
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_EQ(mesh->indices.size(), 3u);
}

TEST(ImportDispatcher, ImportTextureUsesMagicForKtx) {
    const std::vector<unsigned char> ktx =
        importDispatcherRead(importDispatcherAsset("arrays.ktx"));
    ASSERT_FALSE(ktx.empty());
    ImportDispatcherTempFile file(
        importDispatcherTempPath("loom_import_dispatcher_array.bin"));
    ASSERT_TRUE(importDispatcherWrite(file.path, ktx));

    EXPECT_EQ(loom::detectImportFormat(file.path.string()),
              loom::ImportFormat::Ktx);
    auto image = loom::importTexture(file.path.string());
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->desc.array_layers, 2u);
}

TEST(ImportDispatcher, ImportMeshRejectsNonMeshFormat) {
    const std::vector<unsigned char> png = {0x89, 'P', 'N', 'G',
                                            0x0D, 0x0A, 0x1A, 0x0A};
    ImportDispatcherTempFile file(
        importDispatcherTempPath("loom_import_dispatcher_notmesh.png"));
    ASSERT_TRUE(importDispatcherWrite(file.path, png));

    auto mesh = loom::importMesh(file.path.string());
    ASSERT_FALSE(mesh);
    EXPECT_EQ(mesh.error().code, loom::ImportErrorCode::Unsupported);
}

TEST(ImportDispatcher, ImportMeshMissingFileReturnsNotFound) {
    auto mesh = loom::importMesh(importDispatcherAsset("missing.obj"));
    ASSERT_FALSE(mesh);
    EXPECT_EQ(mesh.error().code, loom::ImportErrorCode::FileNotFound);
}

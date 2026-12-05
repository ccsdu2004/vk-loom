#include <loom_ext/prototype/PrototypeScene.h>

#include <loom/Renderer.h>
#include <loom/import/Import.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <span>
#include <utility>

namespace loom::prototype {
namespace {

template <typename T>
Expected<void, Error> setUniformValue(Material& material, std::uint32_t binding,
                                      const T& value) {
    return material.setUniform(
        binding, std::as_bytes(std::span<const T>(&value, 1)));
}

}  // namespace

Expected<void, Error> PrototypeScene::setWorld(const glm::mat4& world) {
    if (!material) {
        return Error{Error::Code::InvalidState, "scene has no material"};
    }
    return setUniformValue(*material.get(), 1, world);
}

Expected<void, Error> PrototypeScene::setViewProjection(
    const glm::mat4& view_projection) {
    if (!material) {
        return Error{Error::Code::InvalidState, "scene has no material"};
    }
    return setUniformValue(*material.get(), 2, view_projection);
}

Expected<PrototypeScene, Error> PrototypeScene::loadFromFile(
    Renderer& renderer, const std::string& mesh_path,
    const std::string& texture_path, ShadingMode shading) {
    MeshImportOptions mesh_options;
    mesh_options.import_texcoords = shading != ShadingMode::SolidColor;

    auto mesh_data = importMesh(mesh_path, mesh_options);
    if (!mesh_data) {
        return mesh_data.error().toError();
    }

    auto mesh = renderer.createMesh(std::move(*mesh_data));
    if (!mesh) {
        return mesh.error();
    }

    PrototypePipelineBuilder builder(renderer);
    builder.shading(shading).cull(CullMode::Back);
    auto material = builder.build();
    if (!material) {
        return material.error();
    }

    PrototypeScene scene;
    scene.mesh = std::move(*mesh);
    scene.material = std::move(*material);

    // Textured / SimplePbr declare an albedo sampler at binding 0. Bind the
    // requested texture, or a 1x1 white fallback so the descriptor is always
    // valid and the scene is drawable out of the box.
    if (shading != ShadingMode::SolidColor) {
        Expected<TextureOwner, Error> texture = [&]()
            -> Expected<TextureOwner, Error> {
            if (!texture_path.empty()) {
                auto image = importTexture(texture_path);
                if (!image) {
                    return image.error().toError();
                }
                return renderer.createTexture(image->desc, image->pixels);
            }
            const std::byte white[4] = {std::byte{0xFF}, std::byte{0xFF},
                                        std::byte{0xFF}, std::byte{0xFF}};
            TextureDesc desc;
            desc.format = TextureFormat::RGBA8_SRGB;
            desc.width = 1;
            desc.height = 1;
            return renderer.createTexture(desc,
                                          std::span<const std::byte>(white, 4));
        }();
        if (!texture) {
            return texture.error();
        }
        auto bound = scene.material->setTexture(0, texture->view());
        if (!bound) {
            return bound.error();
        }
        scene.texture = std::move(*texture);
    }

    return scene;
}

}  // namespace loom::prototype

#include <loom/Material.h>

#include <loom/internal/Pipeline.h>
#include <loom/internal/ResourceFactory.h>

#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace loom {

struct Material::Impl {
    struct Entry {
        bool                   is_texture = false;
        TextureHandle          texture;
        std::vector<std::byte> data;
    };

    ~Impl() {
        if (gpu.destroy) {
            gpu.destroy();
        }
    }

    mutable std::mutex mutex;
    std::vector<UniformBufferDesc> uniform_buffers;
    std::vector<ImageViewDesc>     image_views;
    std::map<uint32_t, Entry>      entries;
    std::vector<Binding>           bindings;
    detail::MaterialGpuData        gpu;
    std::unique_ptr<Pipeline>      pipeline;

    const UniformBufferDesc* findUniform(uint32_t binding) const noexcept {
        for (const UniformBufferDesc& desc : uniform_buffers) {
            if (desc.binding == binding) {
                return &desc;
            }
        }
        return nullptr;
    }

    const ImageViewDesc* findImage(uint32_t binding) const noexcept {
        for (const ImageViewDesc& desc : image_views) {
            if (desc.binding == binding) {
                return &desc;
            }
        }
        return nullptr;
    }

    void rebuildBindings() {
        bindings.clear();
        bindings.reserve(entries.size());
        for (const auto& [binding, entry] : entries) {
            Binding view;
            view.binding = binding;
            if (entry.is_texture) {
                view.resource = entry.texture;
            } else {
                view.uniform_data =
                    std::span<const std::byte>(entry.data.data(), entry.data.size());
            }
            bindings.push_back(view);
        }
    }
};

Material::Material(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Material::~Material() = default;

Material::Material(Material&&) noexcept = default;

Material& Material::operator=(Material&&) noexcept = default;

Expected<void, Error> Material::setTexture(uint32_t binding,
                                           TextureHandle texture) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTexture: material is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->findImage(binding) == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTexture: binding is not declared in "
                     "MaterialDesc::image_views"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.is_texture = true;
    entry.texture = texture;
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setUniform(uint32_t binding,
                                           std::span<const std::byte> data) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setUniform: material is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    const UniformBufferDesc* desc = impl_->findUniform(binding);
    if (desc == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setUniform: binding is not declared in "
                     "MaterialDesc::uniform_buffers"};
    }
    if (desc->size != data.size()) {
        return Error{Error::Code::InvalidMaterialUniformSize,
                     "Material::setUniform: data size does not match the "
                     "declared UniformBufferDesc::size"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.is_texture = false;
    entry.texture = TextureHandle{};
    entry.data.assign(data.begin(), data.end());
    impl_->rebuildBindings();
    return {};
}

PipelineHandle Material::pipeline() const noexcept {
    if (impl_ == nullptr || impl_->pipeline == nullptr) {
        return {};
    }
    const BorrowedResource<Pipeline> borrowed(impl_->pipeline.get());
    return PipelineHandle(borrowed);
}

std::span<const Material::Binding> Material::bindings() const noexcept {
    if (impl_ == nullptr) {
        return {};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return std::span<const Binding>(impl_->bindings.data(), impl_->bindings.size());
}

namespace detail {

Expected<std::unique_ptr<Material>, Error> ResourceFactory::makeMaterial(
    const MaterialDesc& desc) {
    if (desc.vertex_shader.empty() || desc.fragment_shader.empty()) {
        return Error{Error::Code::InvalidMaterialMissingShader,
                     "create_material: vertex_shader and fragment_shader are "
                     "required"};
    }

    std::set<uint32_t> declared;
    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        if (!declared.insert(uniform.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate uniform buffer binding"};
        }
    }
    for (const ImageViewDesc& image : desc.image_views) {
        if (!declared.insert(image.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate image view binding"};
        }
    }

    auto impl = std::make_unique<Material::Impl>();
    impl->uniform_buffers = desc.uniform_buffers;
    impl->image_views = desc.image_views;
    return std::unique_ptr<Material>(new Material(std::move(impl)));
}

void ResourceFactory::attachMaterialGpuData(Material& material,
                                            MaterialGpuData data) {
    if (material.impl_ == nullptr) {
        return;
    }
    if (material.impl_->gpu.destroy) {
        material.impl_->gpu.destroy();
    }
    material.impl_->gpu = std::move(data);
    if (material.impl_->gpu.pipeline_layout != nullptr) {
        material.impl_->pipeline = std::make_unique<Pipeline>();
    }
}

const MaterialGpuData& ResourceFactory::materialGpuData(
    const Material& material) {
    static const MaterialGpuData empty;
    return material.impl_ != nullptr ? material.impl_->gpu : empty;
}

}  // namespace detail

}  // namespace loom

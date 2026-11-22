#include <loom/BufferView.h>
#include <loom/Material.h>

#include <loom/internal/Pipeline.h>
#include <loom/internal/ResourceFactory.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace loom {

struct Material::Impl {
    enum class EntryKind {
        Uniform,
        Texture,
        InputAttachment,
        Storage,
        BufferView,
        StorageImage
    };

    struct Entry {
        EntryKind                     kind = EntryKind::Uniform;
        TextureHandle                 texture;
        std::vector<TextureHandle>    textures;
        BufferHandle                  storage;
        BufferViewHandle              buffer_view;
        std::vector<std::byte>        data;
    };

    ~Impl() {
        if (gpu.destroy) {
            gpu.destroy();
        }
    }

    mutable std::mutex mutex;
    std::vector<UniformBufferDesc>     uniform_buffers;
    std::vector<StorageBufferDesc>     storage_buffers;
    std::vector<UniformTexelBufferDesc> uniform_texel_buffers;
    std::vector<StorageTexelBufferDesc> storage_texel_buffers;
    std::vector<ImageViewDesc>         image_views;
    std::vector<StorageImageDesc>      storage_images;
    std::vector<InputAttachmentDesc>   input_attachments;
    std::vector<PushConstantRangeDesc> push_constants;
    int32_t                            item_transform_binding = -1;
    std::map<uint32_t, Entry>          entries;
    std::vector<Binding>               bindings;
    std::vector<std::byte>             push_constant_data;
    detail::MaterialGpuData            gpu;
    std::unique_ptr<Pipeline>          pipeline;

    const UniformBufferDesc* findUniform(uint32_t binding) const noexcept {
        for (const UniformBufferDesc& desc : uniform_buffers) {
            if (desc.binding == binding) {
                return &desc;
            }
        }
        return nullptr;
    }

    const StorageBufferDesc* findStorage(uint32_t binding) const noexcept {
        for (const StorageBufferDesc& desc : storage_buffers) {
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

    const StorageImageDesc* findStorageImage(
        uint32_t binding) const noexcept {
        for (const StorageImageDesc& desc : storage_images) {
            if (desc.binding == binding) {
                return &desc;
            }
        }
        return nullptr;
    }

    const InputAttachmentDesc* findInputAttachment(
        uint32_t binding) const noexcept {
        for (const InputAttachmentDesc& desc : input_attachments) {
            if (desc.binding == binding) {
                return &desc;
            }
        }
        return nullptr;
    }

    bool declaresTexelBuffer(uint32_t binding) const noexcept {
        for (const UniformTexelBufferDesc& desc : uniform_texel_buffers) {
            if (desc.binding == binding) {
                return true;
            }
        }
        for (const StorageTexelBufferDesc& desc : storage_texel_buffers) {
            if (desc.binding == binding) {
                return true;
            }
        }
        return false;
    }

    void rebuildBindings() {
        bindings.clear();
        bindings.reserve(entries.size());
        for (const auto& [binding, entry] : entries) {
            Binding view;
            view.binding = binding;
            switch (entry.kind) {
                case EntryKind::Texture:
                    view.resource = entry.textures.empty()
                                        ? entry.texture
                                        : entry.textures.front();
                    view.textures = entry.textures;
                    break;
                case EntryKind::InputAttachment:
                    view.resource = entry.texture;
                    view.input_attachment = true;
                    break;
                case EntryKind::StorageImage:
                    view.resource = entry.textures.empty()
                                        ? entry.texture
                                        : entry.textures.front();
                    view.textures = entry.textures;
                    view.storage_image = true;
                    break;
                case EntryKind::Storage:
                    view.resource = entry.storage;
                    break;
                case EntryKind::BufferView:
                    view.buffer_view = entry.buffer_view;
                    break;
                case EntryKind::Uniform:
                    view.uniform_data = entry.data;
                    break;
            }
            bindings.push_back(view);
        }
    }
};

Material::Material(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Material::~Material() = default;

Material::Material(Material&&) noexcept = default;

Expected<void, Error> Material::setTexture(uint32_t binding,
                                           TextureHandle texture) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTexture: material is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    const ImageViewDesc* image = impl_->findImage(binding);
    if (image == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTexture: binding is not declared in "
                     "MaterialDesc::image_views"};
    }
    if (image->descriptor_count > 1 || image->runtime_array) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTexture: binding declares multiple "
                     "descriptors; use setTextures"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::Texture;
    entry.texture = texture;
    entry.textures.clear();
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setTextures(
    uint32_t binding, std::span<const TextureHandle> textures) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTextures: material is empty"};
    }
    if (textures.empty()) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTextures: texture list is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    const ImageViewDesc* image = impl_->findImage(binding);
    if (image == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTextures: binding is not declared in "
                     "MaterialDesc::image_views"};
    }
    const uint32_t declared =
        image->descriptor_count == 0 ? 1 : image->descriptor_count;
    const bool runtime_supported =
        impl_->gpu.runtime_descriptor_array_supported;
    if (image->runtime_array && runtime_supported) {
        if (textures.size() > image->max_descriptors) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "Material::setTextures: texture count exceeds "
                         "ImageViewDesc::max_descriptors"};
        }
    } else if (textures.size() != declared) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setTextures: texture count does not match "
                     "ImageViewDesc::descriptor_count (runtime descriptor "
                     "arrays may be unavailable on this device)"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::Texture;
    entry.texture = textures.front();
    entry.textures.assign(textures.begin(), textures.end());
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setInputAttachment(uint32_t binding,
                                                   TextureHandle texture) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setInputAttachment: material is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->findInputAttachment(binding) == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setInputAttachment: binding is not declared "
                     "in MaterialDesc::input_attachments"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::InputAttachment;
    entry.texture = texture;
    entry.textures.clear();
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setStorageImage(uint32_t binding,
                                                TextureHandle texture) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImage: material is empty"};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const StorageImageDesc* image = impl_->findStorageImage(binding);
    if (image == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImage: binding is not declared in "
                     "MaterialDesc::storage_images"};
    }
    if (image->runtime_array) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImage: binding is a runtime array; "
                     "use setStorageImages"};
    }
    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::StorageImage;
    entry.texture = texture;
    entry.textures.clear();
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setStorageImages(
    uint32_t binding, std::span<const TextureHandle> textures) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImages: material is empty"};
    }
    if (textures.empty()) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImages: texture list is empty"};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const StorageImageDesc* image = impl_->findStorageImage(binding);
    if (image == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImages: binding is not declared in "
                     "MaterialDesc::storage_images"};
    }
    const bool runtime_supported =
        impl_->gpu.runtime_descriptor_array_supported;
    if (image->runtime_array && runtime_supported) {
        if (textures.size() > image->max_descriptors) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "Material::setStorageImages: texture count exceeds "
                         "StorageImageDesc::max_descriptors"};
        }
    } else if (textures.size() != 1) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorageImages: non-runtime storage image "
                     "bindings take exactly one texture"};
    }
    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::StorageImage;
    entry.texture = textures.front();
    entry.textures.assign(textures.begin(), textures.end());
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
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
    entry.kind = Impl::EntryKind::Uniform;
    entry.texture = TextureHandle{};
    entry.textures.clear();
    entry.storage = BufferHandle{};
    entry.buffer_view = BufferViewHandle{};
    entry.data.assign(data.begin(), data.end());
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setStorage(uint32_t binding,
                                           BufferHandle buffer) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorage: material is empty"};
    }
    if (!buffer) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorage: buffer is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->findStorage(binding) == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setStorage: binding is not declared in "
                     "MaterialDesc::storage_buffers"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::Storage;
    entry.texture = TextureHandle{};
    entry.textures.clear();
    entry.storage = buffer;
    entry.buffer_view = BufferViewHandle{};
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setBufferView(uint32_t binding,
                                              BufferViewHandle view) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setBufferView: material is empty"};
    }
    if (!view) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setBufferView: buffer view is empty"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->declaresTexelBuffer(binding)) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setBufferView: binding is not declared in "
                     "MaterialDesc uniform/storage_texel_buffers"};
    }

    Impl::Entry& entry = impl_->entries[binding];
    entry.kind = Impl::EntryKind::BufferView;
    entry.texture = TextureHandle{};
    entry.textures.clear();
    entry.storage = BufferHandle{};
    entry.buffer_view = view;
    entry.data.clear();
    impl_->rebuildBindings();
    return {};
}

Expected<void, Error> Material::setPushConstants(
    std::span<const std::byte> data) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setPushConstants: material is empty"};
    }
    if (impl_->push_constants.empty()) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Material::setPushConstants: no push constant ranges are "
                     "declared"};
    }

    uint32_t total = 0;
    for (const PushConstantRangeDesc& range : impl_->push_constants) {
        total = std::max(total, range.offset + range.size);
    }
    if (data.size() > total) {
        return Error{Error::Code::InvalidMaterialUniformSize,
                     "Material::setPushConstants: data exceeds declared "
                     "push constant range"};
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->push_constant_data.assign(data.begin(), data.end());
    return {};
}

std::vector<std::byte> Material::pushConstantData() const {
    if (impl_ == nullptr) {
        return {};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->push_constant_data;
}

bool Material::declaresUniform(uint32_t binding) const noexcept {
    if (impl_ == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->findUniform(binding) != nullptr;
}

int32_t Material::itemTransformBinding() const noexcept {
    return impl_ != nullptr ? impl_->item_transform_binding : -1;
}

PipelineHandle Material::pipeline() const noexcept {
    if (impl_ == nullptr || impl_->pipeline == nullptr) {
        return {};
    }
    const BorrowedResource<Pipeline> borrowed(impl_->pipeline.get());
    return PipelineHandle(borrowed);
}

std::vector<Material::Binding> Material::bindings() const {
    if (impl_ == nullptr) {
        return {};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->bindings;
}

uint32_t Material::samplerCapacity(uint32_t binding) const noexcept {
    if (impl_ == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const ImageViewDesc* image = impl_->findImage(binding);
    if (image == nullptr) {
        return 0;
    }
    if (image->runtime_array && impl_->gpu.runtime_descriptor_array_supported) {
        return image->max_descriptors;
    }
    return image->descriptor_count == 0 ? 1 : image->descriptor_count;
}

std::vector<Material::BindingSnapshot> Material::bindingSnapshot() const {
    std::vector<BindingSnapshot> snapshot;
    if (impl_ == nullptr) {
        return snapshot;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    snapshot.reserve(impl_->bindings.size());
    for (const Binding& binding : impl_->bindings) {
        BindingSnapshot copy;
        copy.binding = binding.binding;
        copy.resource = binding.resource;
        copy.uniform_data.assign(binding.uniform_data.begin(),
                                 binding.uniform_data.end());
        copy.textures.assign(binding.textures.begin(),
                             binding.textures.end());
        copy.buffer_view = binding.buffer_view;
        copy.input_attachment = binding.input_attachment;
        copy.storage_image = binding.storage_image;
        snapshot.push_back(std::move(copy));
    }
    return snapshot;
}

std::vector<std::byte> Material::pushConstantsSnapshot() const {
    if (impl_ == nullptr) {
        return {};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->push_constant_data;
}

void Material::bindingSnapshot(std::vector<BindingSnapshot>& out) const {
    if (impl_ == nullptr) {
        out.clear();
        return;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const size_t count = impl_->bindings.size();
    out.resize(count);
    size_t index = 0;
    for (const Binding& binding : impl_->bindings) {
        BindingSnapshot& copy = out[index++];
        copy.binding = binding.binding;
        copy.resource = binding.resource;
        copy.uniform_data.assign(binding.uniform_data.begin(),
                                 binding.uniform_data.end());
        copy.textures.assign(binding.textures.begin(),
                             binding.textures.end());
        copy.buffer_view = binding.buffer_view;
        copy.input_attachment = binding.input_attachment;
        copy.storage_image = binding.storage_image;
    }
    for (size_t stale = count; stale < out.size(); ++stale) {
        out[stale] = BindingSnapshot{};
    }
}

void Material::pushConstantsSnapshot(std::vector<std::byte>& out) const {
    if (impl_ == nullptr) {
        out.clear();
        return;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    out.assign(impl_->push_constant_data.begin(),
               impl_->push_constant_data.end());
}

namespace detail {

Expected<std::unique_ptr<Material>, Error> ResourceFactory::makeMaterial(
    const MaterialDesc& desc) {
    const bool has_compute = !desc.compute_shader.empty();
    if (has_compute) {
        if (!desc.input_attachments.empty()) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: compute materials cannot declare "
                         "input attachments"};
        }
        if (!desc.vertex_shader.empty() || !desc.fragment_shader.empty() ||
            !desc.geometry_shader.empty() ||
            !desc.tessellation_control_shader.empty() ||
            !desc.tessellation_evaluation_shader.empty()) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: a compute material cannot declare "
                         "graphics shader stages"};
        }
    } else {
        if (desc.vertex_shader.empty() || desc.fragment_shader.empty()) {
            return Error{Error::Code::InvalidMaterialMissingShader,
                         "create_material: vertex_shader and fragment_shader "
                         "are required"};
        }
        const bool has_tessellation_control =
            !desc.tessellation_control_shader.empty();
        const bool has_tessellation_evaluation =
            !desc.tessellation_evaluation_shader.empty();
        if (has_tessellation_control != has_tessellation_evaluation) {
            return Error{Error::Code::InvalidMaterialMissingShader,
                         "create_material: tessellation_control_shader and "
                         "tessellation_evaluation_shader must be provided "
                         "together"};
        }
        if (desc.patch_control_points == 0) {
            return Error{
                Error::Code::InvalidMaterialBinding,
                "create_material: patch_control_points must be non-zero"};
        }
    }

    std::set<uint32_t> declared;
    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        if (!declared.insert(uniform.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate uniform buffer binding"};
        }
    }
    for (const StorageBufferDesc& storage : desc.storage_buffers) {
        if (!declared.insert(storage.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage buffer binding"};
        }
    }
    for (const UniformTexelBufferDesc& texel : desc.uniform_texel_buffers) {
        if (!declared.insert(texel.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate uniform texel buffer "
                         "binding"};
        }
    }
    for (const StorageTexelBufferDesc& texel : desc.storage_texel_buffers) {
        if (!declared.insert(texel.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage texel buffer "
                         "binding"};
        }
    }
    for (const ImageViewDesc& image : desc.image_views) {
        if (!declared.insert(image.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate image view binding"};
        }
    }
    for (const InputAttachmentDesc& input : desc.input_attachments) {
        if (!declared.insert(input.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate input attachment binding"};
        }
    }
    for (const StorageImageDesc& image : desc.storage_images) {
        if (!declared.insert(image.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage image binding"};
        }
    }

    for (const PushConstantRangeDesc& range : desc.push_constants) {
        if (range.size == 0) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: push constant range has zero size"};
        }
    }

    if (desc.item_transform_buffer_binding >= 0) {
        bool declared = false;
        for (const StorageBufferDesc& storage : desc.storage_buffers) {
            if (storage.binding ==
                static_cast<uint32_t>(desc.item_transform_buffer_binding)) {
                declared = true;
                break;
            }
        }
        if (!declared) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: item_transform_buffer_binding must "
                         "be declared in storage_buffers"};
        }
    }

    auto impl = std::make_unique<Material::Impl>();
    impl->uniform_buffers = desc.uniform_buffers;
    impl->storage_buffers = desc.storage_buffers;
    impl->uniform_texel_buffers = desc.uniform_texel_buffers;
    impl->storage_texel_buffers = desc.storage_texel_buffers;
    impl->image_views = desc.image_views;
    impl->storage_images = desc.storage_images;
    impl->input_attachments = desc.input_attachments;
    impl->push_constants = desc.push_constants;
    impl->item_transform_binding = desc.item_transform_buffer_binding;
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

MaterialGpuData& ResourceFactory::materialGpuData(Material& material) {
    static MaterialGpuData empty;
    return material.impl_ != nullptr ? material.impl_->gpu : empty;
}

}  // namespace detail

}  // namespace loom

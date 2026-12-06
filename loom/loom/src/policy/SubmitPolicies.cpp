#include <loom/policy/SubmitPolicy.h>

#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/MeshData.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <span>
#include <vector>

namespace loom {
namespace {

class SubmitPolicyHelpers final {
public:
    static MaterialHandle effectiveMaterial(const SubmitContext& context,
                                            const RenderItem& item);
    static void writeWorldTransform(MaterialHandle material, uint32_t binding,
                                    const glm::mat4& world_transform);
    static bool usesTransformStorage(MaterialHandle material) noexcept;
    static void bindItemTransforms(const SubmitContext& context,
                                   MaterialHandle material);
    static void drawItem(CommandBuffer& command_buffer,
                         const RenderItem& item,
                         uint32_t first_instance = 0);
    static void bindMesh(CommandBuffer& command_buffer,
                         const RenderItem& item);
    static void submitItem(const SubmitContext& context,
                           const RenderItem& item,
                           uint32_t per_item_transform_binding,
                           uint32_t first_instance);
};

MaterialHandle SubmitPolicyHelpers::effectiveMaterial(const SubmitContext& context,
                                 const RenderItem& item) {
    return context.override_material ? context.override_material : item.material;
}

void SubmitPolicyHelpers::writeWorldTransform(MaterialHandle material, uint32_t binding,
                         const glm::mat4& world_transform) {
    if (!material) {
        return;
    }

    const std::span<const glm::mat4> transform(&world_transform, 1);
    auto written =
        material.get()->setUniform(binding, std::as_bytes(transform));
    if (!written) {
        std::fprintf(stderr,
                     "loom: SubmitPolicy: material does not declare per-item "
                     "transform binding %u; skipping world_transform\n",
                     binding);
    }
}

bool SubmitPolicyHelpers::usesTransformStorage(MaterialHandle material) noexcept {
    return material && material.get()->itemTransformBinding() >= 0;
}

void SubmitPolicyHelpers::bindItemTransforms(const SubmitContext& context,
                        MaterialHandle material) {
    if (!context.item_transforms || !material) {
        return;
    }
    const int32_t binding = material.get()->itemTransformBinding();
    if (binding < 0) {
        return;
    }
    (void)material.get()->setStorage(static_cast<uint32_t>(binding),
                                     context.item_transforms);
}

void SubmitPolicyHelpers::drawItem(CommandBuffer& command_buffer, const RenderItem& item,
              uint32_t first_instance) {
    if (!item.mesh) {
        return;
    }

    const uint32_t instance_count =
        item.instance_count == 0 ? 1u : item.instance_count;
    const uint32_t index_count =
        static_cast<uint32_t>(item.mesh.get()->indexCount());
    if (index_count > 0) {
        command_buffer.drawIndexed(index_count, instance_count, 0, 0,
                                   first_instance);
        return;
    }

    const uint32_t vertex_count =
        static_cast<uint32_t>(item.mesh.get()->vertexCount());
    if (vertex_count > 0) {
        command_buffer.draw(vertex_count, instance_count, 0, first_instance);
    }
}

void SubmitPolicyHelpers::bindMesh(CommandBuffer& command_buffer, const RenderItem& item) {
    if (!item.mesh) {
        return;
    }

    const Mesh& mesh = *item.mesh.get();
    if (const BufferHandle vertex_buffer = mesh.vertexBuffer()) {
        command_buffer.bindVertexBuffer(0, vertex_buffer);
    }
    if (const BufferHandle index_buffer = mesh.indexBuffer()) {
        command_buffer.bindIndexBuffer(index_buffer);
    }
}

void SubmitPolicyHelpers::submitItem(const SubmitContext& context, const RenderItem& item,
                uint32_t per_item_transform_binding,
                uint32_t first_instance) {
    const MaterialHandle material = SubmitPolicyHelpers::effectiveMaterial(context, item);
    if (!material) {
        return;
    }

    const bool storage_transforms = SubmitPolicyHelpers::usesTransformStorage(material);
    SubmitPolicyHelpers::bindMesh(context.command_buffer, item);
    if (item.instance_buffer) {
        context.command_buffer.bindInstanceBuffer(
            kInstanceVertexBinding, item.instance_buffer);
    }
    if (!storage_transforms) {
        SubmitPolicyHelpers::writeWorldTransform(material, per_item_transform_binding,
                            item.world_transform);
    }
    SubmitPolicyHelpers::bindItemTransforms(context, material);
    if (item.mesh) {
        context.command_buffer.bindMaterial(
            material, item.mesh.get()->vertexLayout());
    } else {
        context.command_buffer.bindMaterial(material, VertexLayout{});
    }
    SubmitPolicyHelpers::drawItem(context.command_buffer, item, first_instance);
}

class ImmediateSubmitPolicy final : public SubmitPolicy {
public:
    explicit ImmediateSubmitPolicy(uint32_t per_item_transform_binding)
        : per_item_transform_binding_(per_item_transform_binding) {}

    const char* name() const noexcept override;
    void submit(const SubmitContext& context) override;

private:
    uint32_t per_item_transform_binding_;
};

class CpuSortedSubmitPolicy final : public SubmitPolicy {
public:
    explicit CpuSortedSubmitPolicy(uint32_t per_item_transform_binding)
        : per_item_transform_binding_(per_item_transform_binding) {}

    const char* name() const noexcept override;
    void submit(const SubmitContext& context) override;

private:
    struct Entry {
        uint32_t        index = 0;
        const Pipeline* pipeline = nullptr;
        uint64_t        sort_key = 0;
    };
    struct PipelineBucket {
        const Pipeline*    pipeline = nullptr;
        std::vector<Entry> entries;
    };

    uint32_t                    per_item_transform_binding_;
    std::vector<PipelineBucket> buckets_;
};

class GpuDrivenSubmitPolicy final : public SubmitPolicy {
public:
    explicit GpuDrivenSubmitPolicy(uint32_t per_item_transform_binding)
        : per_item_transform_binding_(per_item_transform_binding),
          fallback_(per_item_transform_binding) {}

    const char* name() const noexcept override;
    void submit(const SubmitContext& context) override;
    bool requiresGpuDriven() const noexcept override;

private:
    uint32_t             per_item_transform_binding_;
    CpuSortedSubmitPolicy fallback_;
};

const char* ImmediateSubmitPolicy::name() const noexcept {
    return "ImmediateSubmitPolicy";
}

void ImmediateSubmitPolicy::submit(const SubmitContext& context) {
    for (uint32_t index = 0; index < context.items.size(); ++index) {
        SubmitPolicyHelpers::submitItem(context, context.items[index],
                   per_item_transform_binding_, index);
    }
}

const char* CpuSortedSubmitPolicy::name() const noexcept {
    return "CpuSortedSubmitPolicy";
}

void CpuSortedSubmitPolicy::submit(const SubmitContext& context) {
    // Bucket items by pipeline in first-seen order, then sort each bucket by
    // sort_key. This groups draws by pipeline without a full O(n log n) sort
    // over all items; the within-bucket sorts are small (usually one key).
    buckets_.clear();
    for (uint32_t index = 0; index < context.items.size(); ++index) {
        const RenderItem& item = context.items[index];
        const MaterialHandle material = SubmitPolicyHelpers::effectiveMaterial(context, item);
        const Pipeline* pipeline =
            material ? material.get()->pipeline().get() : nullptr;

        std::vector<Entry>* entries = nullptr;
        for (PipelineBucket& bucket : buckets_) {
            if (bucket.pipeline == pipeline) {
                entries = &bucket.entries;
                break;
            }
        }
        if (entries == nullptr) {
            buckets_.push_back(PipelineBucket{pipeline, {}});
            entries = &buckets_.back().entries;
        }
        entries->push_back(Entry{index, pipeline, item.sort_key});
    }

    for (PipelineBucket& bucket : buckets_) {
        std::stable_sort(bucket.entries.begin(), bucket.entries.end(),
                         [](const Entry& lhs, const Entry& rhs) {
                             if (lhs.sort_key != rhs.sort_key) {
                                 return lhs.sort_key < rhs.sort_key;
                             }
                             return lhs.index < rhs.index;
                         });
        for (const Entry& entry : bucket.entries) {
            SubmitPolicyHelpers::submitItem(
                context, context.items[entry.index],
                per_item_transform_binding_, entry.index);
        }
    }
    buckets_.clear();
}

const char* GpuDrivenSubmitPolicy::name() const noexcept {
    return "GpuDrivenSubmitPolicy";
}

bool GpuDrivenSubmitPolicy::requiresGpuDriven() const noexcept { return true; }

void GpuDrivenSubmitPolicy::submit(const SubmitContext& context) {
    IndirectDrawCommands* indirect =
        context.command_buffer.indirectDrawCommands();
    if (indirect == nullptr || !context.gpu_culled ||
        !context.indirect_commands || context.indirect_stride < 20) {
        fallback_.submit(context);
        return;
    }

    uint32_t command_index = 0;
    while (command_index < context.items.size()) {
        const RenderItem& item = context.items[command_index];
        if (item.instance_buffer) {
            // Per-instance vertex streams are not encoded in the indirect
            // command format; fall back only for this item.
            SubmitPolicyHelpers::submitItem(context, item, per_item_transform_binding_,
                       command_index);
            ++command_index;
            continue;
        }
        const MaterialHandle material = SubmitPolicyHelpers::effectiveMaterial(context, item);
        if (!material) {
            ++command_index;
            continue;
        }

        const Mesh* mesh = item.mesh ? item.mesh.get() : nullptr;
        const bool indexed = mesh != nullptr && mesh->indexCount() > 0;
        const bool storage_transforms = SubmitPolicyHelpers::usesTransformStorage(material);
        if (storage_transforms &&
            !context.supports_draw_indirect_first_instance) {
            fallback_.submit(context);
            return;
        }
        const bool can_batch =
            context.supports_multi_draw_indirect && mesh != nullptr &&
            (storage_transforms ||
             !material.get()->declaresUniform(per_item_transform_binding_));

        uint32_t run_length = 1;
        if (can_batch) {
            while (command_index + run_length < context.items.size()) {
                const RenderItem& next =
                    context.items[command_index + run_length];
                const MaterialHandle next_material =
                    SubmitPolicyHelpers::effectiveMaterial(context, next);
                if (!next_material ||
                    next_material.get() != material.get() || !next.mesh ||
                    next.mesh.get() != mesh || next.instance_buffer) {
                    break;
                }
                const bool next_indexed =
                    next.mesh.get()->indexCount() > 0;
                if (next_indexed != indexed) {
                    break;
                }
                ++run_length;
            }
        }

        SubmitPolicyHelpers::bindMesh(context.command_buffer, item);
        if (!can_batch && !storage_transforms) {
            SubmitPolicyHelpers::writeWorldTransform(material, per_item_transform_binding_,
                                item.world_transform);
        }
        SubmitPolicyHelpers::bindItemTransforms(context, material);
        if (mesh != nullptr) {
            context.command_buffer.bindMaterial(material,
                                                mesh->vertexLayout());
        } else {
            context.command_buffer.bindMaterial(material, VertexLayout{});
        }

        const uint64_t command_offset =
            static_cast<uint64_t>(command_index) * context.indirect_stride;
        if (indexed) {
            indirect->drawIndexedIndirect(context.indirect_commands,
                                          command_offset, run_length,
                                          context.indirect_stride);
        } else if (mesh != nullptr) {
            indirect->drawIndirect(context.indirect_commands, command_offset,
                                   run_length, context.indirect_stride);
        }
        command_index += run_length;
    }
}

}  // namespace

std::unique_ptr<SubmitPolicy> createCpuSortedSubmitPolicy(
    uint32_t per_item_transform_binding) {
    return std::make_unique<CpuSortedSubmitPolicy>(per_item_transform_binding);
}

std::unique_ptr<SubmitPolicy> createImmediateSubmitPolicy(
    uint32_t per_item_transform_binding) {
    return std::make_unique<ImmediateSubmitPolicy>(per_item_transform_binding);
}

std::unique_ptr<SubmitPolicy> createGpuDrivenSubmitPolicy(
    uint32_t per_item_transform_binding) {
    return std::make_unique<GpuDrivenSubmitPolicy>(per_item_transform_binding);
}

}  // namespace loom

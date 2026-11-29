#pragma once

#include <gtest/gtest.h>

#include <loom_ext/geometry/Primitives.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/policy/SubmitPolicy.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {

struct MaterialHolder {
    std::shared_ptr<loom::Material>      storage;
    loom::SharedResource<loom::Material> resource;
    loom::MaterialHandle                 handle;

    explicit MaterialHolder(std::unique_ptr<loom::Material> material)
        : storage(std::move(material)), resource(storage), handle(resource) {}
};

struct MeshHolder {
    std::shared_ptr<loom::Mesh>      storage;
    loom::SharedResource<loom::Mesh> resource;
    loom::MeshHandle                 handle;

    explicit MeshHolder(std::unique_ptr<loom::Mesh> mesh)
        : storage(std::move(mesh)), resource(storage), handle(resource) {}
};

std::unique_ptr<MaterialHolder> makeMaterialHolder(bool declare_transform,
                                                   uint32_t binding = 1) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    if (declare_transform) {
        desc.uniform_buffers.push_back(
            {binding, static_cast<uint32_t>(sizeof(glm::mat4))});
    }

    auto created = loom::detail::ResourceFactory::makeMaterial(desc);
    if (!created) {
        return nullptr;
    }
    return std::make_unique<MaterialHolder>(std::move(*created));
}

std::unique_ptr<MaterialHolder> makeInstancedMaterialHolder() {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    loom::VertexLayout instance_layout;
    instance_layout.stride = static_cast<uint32_t>(sizeof(glm::mat4));
    instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
        {5, loom::VertexFormat::FLOAT4, 32},
        {6, loom::VertexFormat::FLOAT4, 48},
    };
    desc.instance_layout = std::move(instance_layout);

    auto created = loom::detail::ResourceFactory::makeMaterial(desc);
    if (!created) {
        return nullptr;
    }
    return std::make_unique<MaterialHolder>(std::move(*created));
}

std::unique_ptr<MaterialHolder> makeTransformStorageMaterialHolder(
    uint32_t binding = 3) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    desc.storage_buffers.push_back({binding});
    desc.item_transform_buffer_binding = static_cast<int32_t>(binding);

    auto created = loom::detail::ResourceFactory::makeMaterial(desc);
    if (!created) {
        return nullptr;
    }
    return std::make_unique<MaterialHolder>(std::move(*created));
}

std::unique_ptr<MeshHolder> makeMeshHolder(bool indexed) {
    loom::MeshData data;
    if (indexed) {
        auto cube = loom::geometry::makeCube(loom::geometry::CubeOptions{});
        if (!cube) {
            return nullptr;
        }
        data = std::move(*cube);
    } else {
        const glm::vec3 positions[3] = {
            {0.0f, -0.5f, 0.0f},
            {0.5f, 0.5f, 0.0f},
            {-0.5f, 0.5f, 0.0f},
        };
        data = loom::mesh_data::fromPositions(
            std::span<const glm::vec3>(positions, 3));
    }
    auto created = loom::detail::ResourceFactory::makeMesh(data);
    if (!created) {
        return nullptr;
    }
    return std::make_unique<MeshHolder>(std::move(*created));
}

void attachDummyGpuBuffers(MeshHolder& mesh, bool indexed) {
    loom::detail::MeshGpuData gpu;
    gpu.vertex_buffer =
        reinterpret_cast<void*>(static_cast<std::uintptr_t>(1));
    gpu.vertex_bytes = 12;
    if (indexed) {
        gpu.index_buffer =
            reinterpret_cast<void*>(static_cast<std::uintptr_t>(2));
        gpu.index_bytes = 12;
    }
    loom::detail::ResourceFactory::attachMeshGpuData(*mesh.storage,
                                                     std::move(gpu));
}

loom::RenderItem makeItem(const MaterialHolder& material,
                          const MeshHolder& mesh, uint64_t sort_key,
                          const glm::mat4& transform = glm::mat4(1.0f)) {
    loom::RenderItem item;
    item.mesh = mesh.handle;
    item.material = material.handle;
    item.world_transform = transform;
    item.sort_key = sort_key;
    return item;
}

struct DrawRecord {
    loom::Material* material = nullptr;
    glm::mat4       transform{1.0f};
    bool            has_transform = false;
    bool            indexed = false;
    uint32_t        count = 0;
    uint32_t        instance_count = 1;
    uint32_t        first_instance = 0;
};

class RecordingCommandBuffer final : public loom::CommandBuffer,
                                     public loom::IndirectDrawCommands {
public:
    void bindVertexBuffer(uint32_t binding, loom::BufferHandle buffer,
                          uint64_t offset) override {
        (void)binding;
        (void)buffer;
        (void)offset;
        ++vertex_bind_calls;
    }

    void bindIndexBuffer(loom::BufferHandle buffer, uint64_t offset) override {
        (void)buffer;
        (void)offset;
        ++index_bind_calls;
    }

    void bindInstanceBuffer(uint32_t binding, loom::BufferHandle buffer,
                            uint64_t offset) override {
        (void)binding;
        (void)buffer;
        (void)offset;
        ++instance_bind_calls;
    }

    void bindMaterial(loom::MaterialHandle material) override {
        bound_material_ = material.get();
        bind_calls.push_back(bound_material_);
    }

    void bindMaterial(loom::MaterialHandle material,
                      const loom::VertexLayout& layout) override {
        layout_stride = layout.stride;
        bindMaterial(material);
    }

    loom::CommandCapability capabilities() const noexcept override {
        return loom::CommandCapability::IndirectDraw;
    }

    void draw(uint32_t vertex_count, uint32_t instance_count,
              uint32_t first_vertex, uint32_t first_instance) override {
        (void)first_vertex;
        recordDraw(vertex_count, false, first_instance, instance_count);
    }

    void drawIndexed(uint32_t index_count, uint32_t instance_count,
                     uint32_t first_index, int32_t vertex_offset,
                     uint32_t first_instance) override {
        (void)first_index;
        (void)vertex_offset;
        recordDraw(index_count, true, first_instance, instance_count);
    }

    void drawIndexedIndirect(loom::BufferHandle buffer, uint64_t offset,
                             uint32_t draw_count,
                             uint32_t stride) override {
        (void)buffer;
        (void)offset;
        (void)stride;
        ++indirect_draws;
        last_indirect_count = draw_count;
    }

    void drawIndirect(loom::BufferHandle buffer, uint64_t offset,
                      uint32_t draw_count, uint32_t stride) override {
        (void)buffer;
        (void)offset;
        (void)stride;
        ++indirect_draws;
        last_indirect_count = draw_count;
    }

    void setViewport(const loom::Viewport& viewport) override {
        (void)viewport;
    }

    void setViewports(std::span<const loom::Viewport> viewports) override {
        (void)viewports;
    }

    void setScissor(const loom::Rect2D& scissor) override { (void)scissor; }
    void setStencilReference(uint32_t) override {}

    void setScissors(std::span<const loom::Rect2D> scissors) override {
        (void)scissors;
    }

    void debugMarkerBegin(const char* name, glm::vec4 color) override {
        (void)name;
        (void)color;
    }

    void debugMarkerEnd() override {}

    loom::EscapeHatch escapeHatch() noexcept override { return {}; }

    loom::IndirectDrawCommands* indirectDrawCommands() noexcept override {
        return this;
    }

    std::vector<DrawRecord>   draws;
    std::vector<loom::Material*> bind_calls;
    uint32_t                  transform_binding = 1;
    uint32_t                  vertex_bind_calls = 0;
    uint32_t                  index_bind_calls = 0;
    uint32_t                  instance_bind_calls = 0;
    uint32_t                  indirect_draws = 0;
    uint32_t                  last_indirect_count = 0;
    uint32_t                  layout_stride = 0;

private:
    void recordDraw(uint32_t count, bool indexed,
                    uint32_t first_instance = 0,
                    uint32_t instance_count = 1) {
        DrawRecord record;
        record.material = bound_material_;
        record.indexed = indexed;
        record.count = count;
        record.instance_count = instance_count;
        record.first_instance = first_instance;
        captureTransform(record);
        draws.push_back(record);
    }

    void captureTransform(DrawRecord& record) const {
        if (bound_material_ == nullptr) {
            return;
        }

        for (const loom::Material::Binding& binding :
             bound_material_->bindings()) {
            if (binding.binding == transform_binding &&
                binding.uniform_data.size() == sizeof(glm::mat4)) {
                std::memcpy(&record.transform, binding.uniform_data.data(),
                            sizeof(glm::mat4));
                record.has_transform = true;
                return;
            }
        }
    }

    loom::Material* bound_material_ = nullptr;
};

loom::FrameContext makeFrame(loom::detail::FrameContextState& state) {
    return loom::detail::ResourceFactory::makeFrameContext(state);
}

}  // namespace

TEST(SubmitPolicy, ImmediateSubmitPolicyDrawsInInputOrder) {
    auto first = makeMaterialHolder(true);
    auto second = makeMaterialHolder(true);
    auto third = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(third);
    ASSERT_TRUE(mesh);

    const std::vector<loom::RenderItem> items = {
        makeItem(*first, *mesh, 30),
        makeItem(*second, *mesh, 10),
        makeItem(*third, *mesh, 20),
    };

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);
    EXPECT_STREQ(policy->name(), "ImmediateSubmitPolicy");

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 3u);
    EXPECT_EQ(command_buffer.draws[0].material, first->storage.get());
    EXPECT_EQ(command_buffer.draws[1].material, second->storage.get());
    EXPECT_EQ(command_buffer.draws[2].material, third->storage.get());
}

TEST(SubmitPolicy, CpuSortedSubmitPolicySortsBySortKey) {
    auto first = makeMaterialHolder(true);
    auto second = makeMaterialHolder(true);
    auto third = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(third);
    ASSERT_TRUE(mesh);

    const std::vector<loom::RenderItem> items = {
        makeItem(*first, *mesh, 30),
        makeItem(*second, *mesh, 10),
        makeItem(*third, *mesh, 20),
    };

    auto policy = loom::createCpuSortedSubmitPolicy();
    ASSERT_TRUE(policy);
    EXPECT_STREQ(policy->name(), "CpuSortedSubmitPolicy");

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 3u);
    EXPECT_EQ(command_buffer.draws[0].material, second->storage.get());
    EXPECT_EQ(command_buffer.draws[1].material, third->storage.get());
    EXPECT_EQ(command_buffer.draws[2].material, first->storage.get());
    EXPECT_TRUE(command_buffer.draws[0].indexed);
}

TEST(SubmitPolicy, SubmitPolicyWritesWorldTransform) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);

    const glm::mat4 transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(4.0f, 5.0f, 6.0f));
    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0, transform)};

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_TRUE(command_buffer.draws[0].has_transform);
    EXPECT_TRUE(command_buffer.draws[0].transform == transform);
}

TEST(SubmitPolicy, SubmitPolicyHonorsMaterialOverride) {
    auto item_material = makeMaterialHolder(true);
    auto other_material = makeMaterialHolder(true);
    auto override_material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(item_material);
    ASSERT_TRUE(other_material);
    ASSERT_TRUE(override_material);
    ASSERT_TRUE(mesh);

    const std::vector<loom::RenderItem> items = {
        makeItem(*item_material, *mesh, 0),
        makeItem(*other_material, *mesh, 1),
    };

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items,
                                      override_material->handle};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 2u);
    EXPECT_EQ(command_buffer.bind_calls.size(), 2u);
    for (const DrawRecord& draw : command_buffer.draws) {
        EXPECT_EQ(draw.material, override_material->storage.get());
    }
    for (const loom::Material* bound : command_buffer.bind_calls) {
        EXPECT_EQ(bound, override_material->storage.get());
    }
}

TEST(SubmitPolicy, SubmitItemsKeepsItemSet) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);

    std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 7),
        makeItem(*material, *mesh, 3),
        makeItem(*material, *mesh, 9),
    };
    const std::vector<loom::RenderItem> before = items;
    const loom::RenderItem* data_before = items.data();

    auto policy = loom::createCpuSortedSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items,
                                      material->handle};
    policy->submit(context);

    ASSERT_EQ(items.size(), before.size());
    EXPECT_EQ(items.data(), data_before);
    for (size_t index = 0; index < items.size(); ++index) {
        EXPECT_EQ(items[index].sort_key, before[index].sort_key);
        EXPECT_TRUE(items[index].world_transform ==
                    before[index].world_transform);
    }
    EXPECT_EQ(command_buffer.draws.size(), items.size());
}

TEST(SubmitPolicy, OverrideWritesPerItemBinding) {
    auto item_material = makeMaterialHolder(true);
    auto override_material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(item_material);
    ASSERT_TRUE(override_material);
    ASSERT_TRUE(mesh);

    const glm::mat4 first_transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::mat4 second_transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.0f, 0.0f));
    const std::vector<loom::RenderItem> items = {
        makeItem(*item_material, *mesh, 0, first_transform),
        makeItem(*item_material, *mesh, 0, second_transform),
    };

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items,
                                      override_material->handle};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 2u);
    EXPECT_TRUE(command_buffer.draws[0].has_transform);
    EXPECT_TRUE(command_buffer.draws[1].has_transform);
    EXPECT_TRUE(command_buffer.draws[0].transform == first_transform);
    EXPECT_TRUE(command_buffer.draws[1].transform == second_transform);
}

TEST(SubmitPolicy, OverrideWithoutBindingWarns) {
    auto item_material = makeMaterialHolder(true);
    auto override_material = makeMaterialHolder(false);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(item_material);
    ASSERT_TRUE(override_material);
    ASSERT_TRUE(mesh);

    const std::vector<loom::RenderItem> items = {
        makeItem(*item_material, *mesh, 0),
    };

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items,
                                      override_material->handle};

    testing::internal::CaptureStderr();
    policy->submit(context);
    const std::string warnings = testing::internal::GetCapturedStderr();

    EXPECT_NE(warnings.find("world_transform"), std::string::npos);
    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_FALSE(command_buffer.draws[0].has_transform);
    EXPECT_EQ(command_buffer.draws[0].material,
              override_material->storage.get());
}

TEST(SubmitPolicy, DoesNotHoldSubmitContextAcrossCalls) {
    auto first = makeMaterialHolder(true);
    auto second = makeMaterialHolder(true);
    auto third = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(third);
    ASSERT_TRUE(mesh);

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    {
        const std::vector<loom::RenderItem> items = {
            makeItem(*first, *mesh, 0)};
        const loom::SubmitContext context{command_buffer, params, frame, items,
                                          {}};
        policy->submit(context);
    }

    {
        const std::vector<loom::RenderItem> items = {
            makeItem(*second, *mesh, 0),
            makeItem(*third, *mesh, 0),
        };
        const loom::SubmitContext context{command_buffer, params, frame, items,
                                          {}};
        policy->submit(context);
    }

    ASSERT_EQ(command_buffer.draws.size(), 3u);
    EXPECT_EQ(command_buffer.draws[0].material, first->storage.get());
    EXPECT_EQ(command_buffer.draws[1].material, second->storage.get());
    EXPECT_EQ(command_buffer.draws[2].material, third->storage.get());
}

TEST(SubmitPolicy, BindsMeshBuffersAndVertexLayout) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);

    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
    };

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    EXPECT_EQ(command_buffer.vertex_bind_calls, 1u);
    EXPECT_EQ(command_buffer.index_bind_calls, 1u);
    EXPECT_EQ(command_buffer.layout_stride,
              mesh->storage->vertexLayout().stride);
    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_EQ(command_buffer.draws[0].material, material->storage.get());
}

TEST(SubmitPolicy, GpuDrivenUsesIndirectCommandsWhenProvided) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 2u);
    EXPECT_TRUE(command_buffer.draws.empty());
    EXPECT_EQ(command_buffer.vertex_bind_calls, 2u);
    EXPECT_EQ(command_buffer.index_bind_calls, 2u);
}

TEST(SubmitPolicy, ImmediateUsesItemTransformStorage) {
    auto material = makeTransformStorageMaterialHolder(3);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
    };

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer transforms("item.transforms");
    loom::BorrowedResource<loom::Buffer> borrowed(&transforms);
    loom::BufferHandle transform_handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.item_transforms = transform_handle;

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 2u);
    EXPECT_EQ(command_buffer.draws[0].first_instance, 0u);
    EXPECT_EQ(command_buffer.draws[1].first_instance, 1u);
    EXPECT_FALSE(command_buffer.draws[0].has_transform);

    bool found_binding = false;
    for (const loom::Material::Binding& binding :
         material->storage->bindings()) {
        if (binding.binding == 3 &&
            std::holds_alternative<loom::BufferHandle>(binding.resource)) {
            found_binding = true;
            EXPECT_EQ(std::get<loom::BufferHandle>(binding.resource).get(),
                      &transforms);
        }
    }
    EXPECT_TRUE(found_binding);
}

TEST(SubmitPolicy, CpuSortedMapsFirstInstanceToItemIndex) {
    auto material = makeTransformStorageMaterialHolder(3);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 30),
        makeItem(*material, *mesh, 10),
        makeItem(*material, *mesh, 20),
    };

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer transforms("item.transforms");
    loom::BorrowedResource<loom::Buffer> borrowed(&transforms);
    loom::BufferHandle transform_handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.item_transforms = transform_handle;

    auto policy = loom::createCpuSortedSubmitPolicy();
    ASSERT_TRUE(policy);
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 3u);
    EXPECT_EQ(command_buffer.draws[0].first_instance, 1u);
    EXPECT_EQ(command_buffer.draws[1].first_instance, 2u);
    EXPECT_EQ(command_buffer.draws[2].first_instance, 0u);
}

TEST(SubmitPolicy, GpuDrivenBatchesWithTransformStorage) {
    auto material = makeTransformStorageMaterialHolder(3);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
        makeItem(*material, *mesh, 2),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle command_handle(borrowed);
    loom::Buffer transforms("item.transforms");
    loom::BorrowedResource<loom::Buffer> borrowed_transforms(&transforms);
    loom::BufferHandle transform_handle(borrowed_transforms);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = command_handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;
    context.item_transforms = transform_handle;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 1u);
    EXPECT_EQ(command_buffer.last_indirect_count, 3u);
    EXPECT_TRUE(command_buffer.draws.empty());
}

TEST(SubmitPolicy, GpuDrivenSkipsBatchingWithoutMultiDraw) {
    auto material = makeMaterialHolder(false);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
        makeItem(*material, *mesh, 2),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;
    context.supports_multi_draw_indirect = false;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 3u);
    EXPECT_EQ(command_buffer.last_indirect_count, 1u);
    EXPECT_TRUE(command_buffer.draws.empty());
}

TEST(SubmitPolicy, GpuDrivenFallsBackForStorageTransformsWithoutFirstInstance) {
    auto material = makeTransformStorageMaterialHolder(3);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle command_handle(borrowed);
    loom::Buffer transforms("item.transforms");
    loom::BorrowedResource<loom::Buffer> borrowed_transforms(&transforms);
    loom::BufferHandle transform_handle(borrowed_transforms);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = command_handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;
    context.item_transforms = transform_handle;
    context.supports_draw_indirect_first_instance = false;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 0u);
    ASSERT_EQ(command_buffer.draws.size(), 2u);
    EXPECT_EQ(command_buffer.draws[0].first_instance, 0u);
    EXPECT_EQ(command_buffer.draws[1].first_instance, 1u);
}

TEST(SubmitPolicy, GpuDrivenBatchesConsecutiveSharedMeshAndMaterial) {
    auto material = makeMaterialHolder(false);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
        makeItem(*material, *mesh, 2),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 1u);
    EXPECT_EQ(command_buffer.last_indirect_count, 3u);
    EXPECT_EQ(command_buffer.vertex_bind_calls, 1u);
    EXPECT_EQ(command_buffer.index_bind_calls, 1u);
    EXPECT_TRUE(command_buffer.draws.empty());
}

TEST(SubmitPolicy, GpuDrivenUsesDrawIndirectForNonIndexedMeshes) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(false);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, false);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle handle(borrowed);

    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;

    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 1u);
    EXPECT_TRUE(command_buffer.draws.empty());
    EXPECT_EQ(command_buffer.vertex_bind_calls, 1u);
    EXPECT_EQ(command_buffer.index_bind_calls, 0u);
}

TEST(SubmitPolicy, GpuDrivenFallsBackWithoutIndirectCommands) {
    auto material = makeMaterialHolder(true);
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 0u);
    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_TRUE(command_buffer.draws[0].indexed);
}

TEST(SubmitPolicy, InstancedItemBindsInstanceBufferAndDrawsInstances) {
    auto material = makeInstancedMaterialHolder();
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    loom::Buffer instances("instances");
    loom::BorrowedResource<loom::Buffer> borrowed(&instances);
    loom::BufferHandle instance_handle(borrowed);

    loom::RenderItem item = makeItem(*material, *mesh, 0);
    item.instance_buffer = instance_handle;
    item.instance_count = 7;

    const std::vector<loom::RenderItem> items = {item};

    auto policy = loom::createImmediateSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    const loom::SubmitContext context{command_buffer, params, frame, items, {}};
    policy->submit(context);

    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_EQ(command_buffer.draws[0].instance_count, 7u);
    EXPECT_EQ(command_buffer.instance_bind_calls, 1u);
}

TEST(SubmitPolicy, GpuDrivenFallsBackForInstancedItems) {
    auto material = makeInstancedMaterialHolder();
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    loom::Buffer instances("instances");
    loom::BorrowedResource<loom::Buffer> borrowed(&instances);
    loom::BufferHandle instance_handle(borrowed);
    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed_commands(&commands);
    loom::BufferHandle command_handle(borrowed_commands);

    loom::RenderItem item = makeItem(*material, *mesh, 0);
    item.instance_buffer = instance_handle;
    item.instance_count = 4;
    const std::vector<loom::RenderItem> items = {item};

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = command_handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;
    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 0u);
    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_EQ(command_buffer.draws[0].instance_count, 4u);
}

TEST(SubmitPolicy, GpuDrivenFallsBackPerInstancedItem) {
    auto material = makeMaterialHolder(false);
    auto instanced_material = makeInstancedMaterialHolder();
    auto mesh = makeMeshHolder(true);
    ASSERT_TRUE(material);
    ASSERT_TRUE(instanced_material);
    ASSERT_TRUE(mesh);
    attachDummyGpuBuffers(*mesh, true);

    loom::Buffer instances("instances");
    loom::BorrowedResource<loom::Buffer> borrowed(&instances);
    loom::BufferHandle instance_handle(borrowed);
    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed_commands(&commands);
    loom::BufferHandle command_handle(borrowed_commands);

    loom::RenderItem instanced = makeItem(*instanced_material, *mesh, 2);
    instanced.instance_buffer = instance_handle;
    instanced.instance_count = 4;

    const std::vector<loom::RenderItem> items = {
        makeItem(*material, *mesh, 0),
        makeItem(*material, *mesh, 1),
        instanced,
    };

    auto policy = loom::createGpuDrivenSubmitPolicy();
    ASSERT_TRUE(policy);

    loom::detail::FrameContextState state;
    auto frame = makeFrame(state);
    const loom::FrameParams params;
    RecordingCommandBuffer command_buffer;
    loom::SubmitContext context{command_buffer, params, frame, items, {}};
    context.indirect_commands = command_handle;
    context.indirect_stride = 20;
    context.gpu_culled = true;
    policy->submit(context);

    EXPECT_EQ(command_buffer.indirect_draws, 1u);
    EXPECT_EQ(command_buffer.last_indirect_count, 2u);
    ASSERT_EQ(command_buffer.draws.size(), 1u);
    EXPECT_EQ(command_buffer.draws[0].instance_count, 4u);
    EXPECT_EQ(command_buffer.instance_bind_calls, 1u);
}

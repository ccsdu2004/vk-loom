#pragma once

#include <gtest/gtest.h>

#include <loom/CommandBuffer.h>

#include <span>

namespace {

class CoreOnlyCommandBuffer final : public loom::CommandBuffer {
public:
    void bindVertexBuffer(uint32_t, loom::BufferHandle, uint64_t) override {}
    void bindIndexBuffer(loom::BufferHandle, uint64_t) override {}
    void bindInstanceBuffer(uint32_t, loom::BufferHandle, uint64_t) override {}
    void bindMaterial(loom::MaterialHandle) override {}
    void bindMaterial(loom::MaterialHandle,
                      const loom::VertexLayout&) override {}
    void draw(uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void drawIndexed(uint32_t, uint32_t, uint32_t, int32_t,
                     uint32_t) override {}
    void setViewport(const loom::Viewport&) override {}
    void setViewports(std::span<const loom::Viewport>) override {}
    void setScissor(const loom::Rect2D&) override {}
    void setStencilReference(uint32_t) override {}
    void setScissors(std::span<const loom::Rect2D>) override {}
    void debugMarkerBegin(const char*, glm::vec4) override {}
    void debugMarkerEnd() override {}
    loom::EscapeHatch escapeHatch() noexcept override { return {}; }
};

class FullCapabilityCommandBuffer final : public loom::CommandBuffer,
                                          public loom::ComputeCommands,
                                          public loom::IndirectDrawCommands,
                                          public loom::QueryCommands,
                                          public loom::SecondaryCommands {
public:
    void bindVertexBuffer(uint32_t, loom::BufferHandle, uint64_t) override {}
    void bindIndexBuffer(loom::BufferHandle, uint64_t) override {}
    void bindInstanceBuffer(uint32_t binding, loom::BufferHandle,
                            uint64_t) override {
        last_instance_binding = binding;
    }
    void bindMaterial(loom::MaterialHandle) override {}
    void bindMaterial(loom::MaterialHandle,
                      const loom::VertexLayout&) override {}
    void draw(uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void drawIndexed(uint32_t, uint32_t, uint32_t, int32_t,
                     uint32_t) override {}
    void setViewport(const loom::Viewport&) override {}
    void setViewports(std::span<const loom::Viewport>) override {}
    void setScissor(const loom::Rect2D&) override {}
    void setStencilReference(uint32_t) override {}
    void setScissors(std::span<const loom::Rect2D>) override {}
    void debugMarkerBegin(const char*, glm::vec4) override {}
    void debugMarkerEnd() override {}
    loom::EscapeHatch escapeHatch() noexcept override { return {}; }

    loom::CommandCapability capabilities() const noexcept override {
        return loom::CommandCapability::Compute |
               loom::CommandCapability::IndirectDraw |
               loom::CommandCapability::Query |
               loom::CommandCapability::Secondary;
    }

    loom::ComputeCommands* computeCommands() noexcept override { return this; }
    loom::IndirectDrawCommands* indirectDrawCommands() noexcept override {
        return this;
    }
    loom::QueryCommands* queryCommands() noexcept override { return this; }
    loom::SecondaryCommands* secondaryCommands() noexcept override {
        return this;
    }

    void bindComputeMaterial(loom::MaterialHandle) override {
        ++compute_binds;
    }
    void dispatch(uint32_t, uint32_t, uint32_t) override { ++dispatches; }
    void drawIndexedIndirect(loom::BufferHandle, uint64_t, uint32_t,
                             uint32_t) override {
        ++indexed_indirect;
    }
    void drawIndirect(loom::BufferHandle, uint64_t, uint32_t,
                      uint32_t) override {
        ++indirect;
    }
    void resetQueryPool(loom::QueryPoolHandle, uint32_t,
                        uint32_t) override {
        ++query_resets;
    }
    void beginQuery(loom::QueryPoolHandle, uint32_t) override {
        ++query_begins;
    }
    void endQuery(loom::QueryPoolHandle) override { ++query_ends; }
    void executeCommands(loom::RecordedCommandsHandle) override {
        ++secondary_executes;
    }

    uint32_t last_instance_binding = 0;
    uint32_t compute_binds = 0;
    uint32_t dispatches = 0;
    uint32_t indexed_indirect = 0;
    uint32_t indirect = 0;
    uint32_t query_resets = 0;
    uint32_t query_begins = 0;
    uint32_t query_ends = 0;
    uint32_t secondary_executes = 0;
};

}  // namespace

TEST(CommandBuffer, OptionalCapabilitiesDefaultToNull) {
    CoreOnlyCommandBuffer command_buffer;
    EXPECT_EQ(command_buffer.capabilities(),
              loom::CommandCapability::None);
    EXPECT_EQ(command_buffer.computeCommands(), nullptr);
    EXPECT_EQ(command_buffer.indirectDrawCommands(), nullptr);
    EXPECT_EQ(command_buffer.queryCommands(), nullptr);
    EXPECT_EQ(command_buffer.secondaryCommands(), nullptr);
}

TEST(CommandBuffer, OptionalCapabilitiesExposeImplementations) {
    FullCapabilityCommandBuffer command_buffer;
    EXPECT_TRUE(loom::hasCommandCapability(
        command_buffer.capabilities(),
        loom::CommandCapability::Compute));
    EXPECT_TRUE(loom::hasCommandCapability(
        command_buffer.capabilities(),
        loom::CommandCapability::IndirectDraw));
    EXPECT_TRUE(loom::hasCommandCapability(
        command_buffer.capabilities(),
        loom::CommandCapability::Query));
    EXPECT_TRUE(loom::hasCommandCapability(
        command_buffer.capabilities(),
        loom::CommandCapability::Secondary));
    ASSERT_NE(command_buffer.computeCommands(), nullptr);
    ASSERT_NE(command_buffer.indirectDrawCommands(), nullptr);
    ASSERT_NE(command_buffer.queryCommands(), nullptr);
    ASSERT_NE(command_buffer.secondaryCommands(), nullptr);

    command_buffer.computeCommands()->bindComputeMaterial({});
    command_buffer.computeCommands()->dispatch(1, 2, 3);
    command_buffer.indirectDrawCommands()->drawIndexedIndirect({}, 0, 2, 20);
    command_buffer.indirectDrawCommands()->drawIndirect({}, 0, 1, 16);
    command_buffer.queryCommands()->resetQueryPool({});
    command_buffer.queryCommands()->beginQuery({}, 0);
    command_buffer.queryCommands()->endQuery({});
    command_buffer.secondaryCommands()->executeCommands({});

    EXPECT_EQ(command_buffer.compute_binds, 1u);
    EXPECT_EQ(command_buffer.dispatches, 1u);
    EXPECT_EQ(command_buffer.indexed_indirect, 1u);
    EXPECT_EQ(command_buffer.indirect, 1u);
    EXPECT_EQ(command_buffer.query_resets, 1u);
    EXPECT_EQ(command_buffer.query_begins, 1u);
    EXPECT_EQ(command_buffer.query_ends, 1u);
    EXPECT_EQ(command_buffer.secondary_executes, 1u);
}

TEST(CommandBuffer, InstanceBindingIsExplicit) {
    FullCapabilityCommandBuffer command_buffer;
    command_buffer.bindInstanceBuffer(loom::kInstanceVertexBinding, {}, 0);
    EXPECT_EQ(command_buffer.last_instance_binding,
              loom::kInstanceVertexBinding);
    EXPECT_EQ(loom::kInstanceVertexBinding, 1u);
}

#pragma once

#include <loom/Error.h>
#include <loom/FrameContext.h>
#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/Predef.h>
#include <loom/RenderGraph.h>
#include <loom/ResourceDesc.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace loom::detail {

class RenderGraphBackend;

// Number of frame slots that may still reference material GPU state (uniform
// slices and descriptor sets). Must match VulkanContext::kMaxFramesInFlight.
inline constexpr uint32_t kMaterialFrameSlots = 2;
// Number of descriptor sets reserved per descriptor pool before a new pool is
// created for the same material.
inline constexpr uint32_t kMaterialDescriptorSetPageSize = 16;

struct MeshGpuData {
    void*    vertex_buffer = nullptr;
    void*    index_buffer = nullptr;
    uint64_t vertex_bytes = 0;
    uint64_t index_bytes = 0;
    std::function<void()> destroy;
};

struct MaterialUniformBuffer {
    uint32_t binding = 0;
    void*    buffer = nullptr;
    void*    memory = nullptr;
    void*    mapped = nullptr;
    void*    vma_allocation = nullptr;
    uint64_t size = 0;        // per-slice element size
    uint64_t stride = 0;      // aligned slice stride
    uint64_t total_size = 0;  // total allocation size
};

struct DescriptorCacheEntry {
    uint32_t    binding = 0;
    const void* value = nullptr;
};

struct MaterialDescriptorPoolSize {
    uint32_t type = 0;
    uint32_t count = 0;
};

struct MaterialDescriptorPool {
    void*    pool = nullptr;
    uint32_t capacity = 0;
    uint32_t allocated = 0;
};

// Immutable descriptor-set variant. A material may need more than one set when
// the same material is bound with different textures/samplers/buffers.
struct MaterialDescriptorSet {
    std::vector<uint64_t> key;
    void*                 set = nullptr;
};

struct MaterialSampler {
    uint32_t binding = 0;
    void*    sampler = nullptr;
    std::shared_ptr<std::vector<void*>> element_samplers;
};

struct MaterialGpuData {
    void* vertex_shader = nullptr;
    void* fragment_shader = nullptr;
    void* geometry_shader = nullptr;
    void* tessellation_control_shader = nullptr;
    void* tessellation_evaluation_shader = nullptr;
    void* compute_shader = nullptr;
    void* descriptor_set_layout = nullptr;
    void* pipeline_layout = nullptr;
    // Guards descriptor-set variants, pools and sampler updates for this
    // material. Per-material instead of a global bind lock.
    std::shared_ptr<std::mutex> bind_mutex;
    std::vector<MaterialDescriptorPool> descriptor_pools;
    std::vector<MaterialDescriptorPoolSize> descriptor_pool_sizes;
    std::vector<MaterialDescriptorSet> descriptor_sets;
    void* descriptor_set = nullptr;
    bool  has_descriptor_bindings = false;
    bool  first_descriptor_set_used = false;
    bool  descriptor_update_after_bind = false;
    std::vector<MaterialSampler> samplers;
    std::vector<MaterialUniformBuffer> uniform_buffers;
    // One cursor per in-flight frame slot; each slot owns a disjoint range of
    // kUniformBufferSlices uniform slices.
    std::shared_ptr<std::array<std::atomic<uint32_t>, kMaterialFrameSlots>>
        uniform_slice_cursors;
    std::vector<TextureFormat>         input_attachment_formats;
    bool  requires_depth = false;
    bool  depth_test = true;
    bool  depth_write = true;
    bool  stencil_enable = false;
    uint32_t stencil_compare = 0;
    uint32_t stencil_fail = 0;
    uint32_t stencil_pass = 0;
    uint32_t stencil_depth_fail = 0;
    uint8_t  stencil_read_mask = 0xFF;
    uint8_t  stencil_write_mask = 0xFF;
    uint32_t blend_mode = 0;
    bool     custom_blend = false;
    bool     blend_enable = false;
    uint32_t blend_src_color = 0;
    uint32_t blend_dst_color = 0;
    uint32_t blend_color_op = 0;
    uint32_t blend_src_alpha = 0;
    uint32_t blend_dst_alpha = 0;
    uint32_t blend_alpha_op = 0;
    uint32_t cull_mode = 0;
    uint32_t polygon_mode = 0;
    float    line_width = 1.0f;
    uint32_t viewport_count = 1;
    uint32_t patch_control_points = 3;
    bool     push_descriptors = false;
    // True when the device supports runtime descriptor arrays, so bindings
    // declared as runtime arrays actually use max_descriptors elements.
    bool     runtime_descriptor_array_supported = false;
    VertexLayout instance_layout{};
    bool     has_instance_layout = false;
    std::function<void()> destroy;
};

class ResourceFactory {
public:
    static Expected<std::unique_ptr<Mesh>, Error> makeMesh(const MeshData& data);
    static Expected<std::unique_ptr<Material>, Error> makeMaterial(
        const MaterialDesc& desc);
    static void attachMeshGpuData(Mesh& mesh, MeshGpuData data);
    static const MeshGpuData& meshGpuData(const Mesh& mesh);
    static void attachMaterialGpuData(Material& material, MaterialGpuData data);
    static const MaterialGpuData& materialGpuData(const Material& material);
    static MaterialGpuData& materialGpuData(Material& material);
    static FrameContext makeFrameContext(FrameContextState& state);
    static RenderGraph makeRenderGraph(
        SubmitPolicy& submit_policy,
        RenderGraphBackend* backend = nullptr);
    static void rebindSubmitPolicy(RenderGraph& graph,
                                   SubmitPolicy& submit_policy);
};

}  // namespace loom::detail

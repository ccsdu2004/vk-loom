#pragma once

#include <loom/Error.h>
#include <loom/FrameContext.h>
#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/Predef.h>
#include <loom/RenderGraph.h>
#include <loom/ResourceDesc.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace loom::detail {

class RenderGraphBackend;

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
    void* descriptor_pool = nullptr;
    void* descriptor_set = nullptr;
    std::vector<MaterialSampler> samplers;
    std::vector<MaterialUniformBuffer> uniform_buffers;
    std::shared_ptr<std::atomic<uint32_t>> uniform_slice_cursor;
    std::vector<DescriptorCacheEntry>  bound_images;
    std::vector<DescriptorCacheEntry>  bound_input_attachments;
    std::vector<DescriptorCacheEntry>  bound_storage_images;
    std::vector<DescriptorCacheEntry>  bound_storage;
    std::vector<DescriptorCacheEntry>  bound_texel_buffers;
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

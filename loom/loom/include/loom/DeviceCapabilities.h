#pragma once

#include <loom/Export.h>

#include <cstdint>

namespace loom {

// Device features that affect which rendering paths are available. Values are
// resolved once when the Renderer creates its Vulkan device.
struct LOOM_API DeviceCapabilities {
    bool dynamic_rendering = false;
    bool timeline_semaphore = false;
    bool compute = false;
    bool geometry_shader = false;
    bool tessellation_shader = false;
    bool multi_draw_indirect = false;
    bool draw_indirect_first_instance = false;
    bool shader_draw_parameters = false;
    bool fill_mode_non_solid = false;
    bool multi_viewport = false;
    bool wide_lines = false;
    bool pipeline_statistics_query = false;
    bool occlusion_query = false;
    bool occlusion_query_precise = false;
    bool timestamp_query = false;
    bool sampler_anisotropy = false;
    bool push_descriptor = false;
    bool subpass_input = false;
    bool descriptor_indexing = false;
    bool runtime_descriptor_array = false;
    bool descriptor_indexing_update_after_bind = false;
    bool dedicated_compute_queue = false;
    bool dedicated_transfer_queue = false;

    uint32_t max_viewports = 1;
    uint32_t max_color_attachments = 1;
    uint32_t max_sample_count = 1;
    bool     depth_resolve = false;
    float    max_sampler_anisotropy = 1.0f;
    float    max_line_width = 1.0f;
};

}  // namespace loom

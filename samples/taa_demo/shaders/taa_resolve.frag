#version 450

// Temporal anti-aliasing resolve. Reprojects the previous frame's resolved
// color through the depth buffer and the previous view-projection, clamps it to
// the current 3x3 neighborhood to limit ghosting, then blends.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D current_color;
layout(set = 0, binding = 1) uniform sampler2D history_color;
layout(set = 0, binding = 2) uniform sampler2D scene_depth;

layout(set = 0, binding = 3) uniform Params {
    vec4 params;  // x = history blend, y = first-frame flag
} p;

layout(set = 0, binding = 4) uniform CurrentInv {
    mat4 inv_view_projection;
} cur;

layout(set = 0, binding = 5) uniform Previous {
    mat4 prev_view_projection;
} previous;

void main() {
    const vec2 uv = v_uv;
    const vec3 current = texture(current_color, uv).rgb;

    const vec2 texel = 1.0 / vec2(textureSize(current_color, 0));
    vec3 neighborhood_min = current;
    vec3 neighborhood_max = current;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const vec3 sample_color =
                texture(current_color, uv + vec2(x, y) * texel).rgb;
            neighborhood_min = min(neighborhood_min, sample_color);
            neighborhood_max = max(neighborhood_max, sample_color);
        }
    }

    const float depth = texture(scene_depth, uv).r;
    vec4 clip = vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec4 world = cur.inv_view_projection * clip;
    world /= world.w;
    const vec4 prev_clip = previous.prev_view_projection * world;
    const vec2 prev_uv = prev_clip.xy / prev_clip.w * 0.5 + 0.5;
    const bool valid = prev_clip.w > 0.0 && prev_uv.x >= 0.0 &&
                       prev_uv.x <= 1.0 && prev_uv.y >= 0.0 &&
                       prev_uv.y <= 1.0;

    vec3 history = texture(history_color, prev_uv).rgb;
    history = clamp(history, neighborhood_min, neighborhood_max);

    const float blend =
        (p.params.y > 0.5 || !valid) ? 0.0 : clamp(p.params.x, 0.0, 0.98);
    out_color = vec4(mix(current, history, blend), 1.0);
}

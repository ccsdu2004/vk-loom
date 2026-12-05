#version 450

// LUT-free morphological anti-aliasing. For edge pixels this blends with the
// pair of neighbours perpendicular to the dominant edge direction. The
// reference SMAA area/search lookup textures are not included; this is a
// self-contained approximation of the SMAA neighborhood-blending stage.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D color_tex;
layout(set = 0, binding = 1) uniform sampler2D edge_tex;

void main() {
    const vec2 uv = v_uv;
    const vec2 ts = 1.0 / vec2(textureSize(color_tex, 0));
    const vec3 center = texture(color_tex, uv).rgb;

    const float edge_left = texture(edge_tex, uv + vec2(-ts.x, 0.0)).r;
    const float edge_right = texture(edge_tex, uv + vec2(ts.x, 0.0)).r;
    const float edge_up = texture(edge_tex, uv + vec2(0.0, -ts.y)).r;
    const float edge_down = texture(edge_tex, uv + vec2(0.0, ts.y)).r;

    const float horizontal = max(edge_left, edge_right);
    const float vertical = max(edge_up, edge_down);

    vec3 result = center;
    if (max(horizontal, vertical) > 0.0) {
        if (horizontal >= vertical) {
            const vec3 left = texture(color_tex, uv + vec2(-ts.x, 0.0)).rgb;
            const vec3 right = texture(color_tex, uv + vec2(ts.x, 0.0)).rgb;
            const float weight = 0.5 * min(horizontal, 1.0);
            result = mix(center, (left + right) * 0.5, weight);
        } else {
            const vec3 up = texture(color_tex, uv + vec2(0.0, -ts.y)).rgb;
            const vec3 down = texture(color_tex, uv + vec2(0.0, ts.y)).rgb;
            const float weight = 0.5 * min(vertical, 1.0);
            result = mix(center, (up + down) * 0.5, weight);
        }
    }
    out_color = vec4(result, 1.0);
}

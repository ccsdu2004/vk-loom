#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;

void main() {
    const vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    const vec3 color = texture(scene_color, uv).rgb;

    const vec2 centered = v_uv * 2.0 - 1.0;
    const float vignette = 1.0 - 0.35 * dot(centered, centered);

    out_color = vec4(color * vignette * vec3(1.10, 0.92, 0.82), 1.0);
}

#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 color = texture(scene_color, uv).rgb;
    float brightness = max(max(color.r, color.g), color.b);
    float contribution = max(brightness - 1.0, 0.0) /
                         max(brightness, 1e-4);
    out_color = vec4(color * contribution, 1.0);
}

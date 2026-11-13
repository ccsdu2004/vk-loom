#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float intensity = max(dot(normal, light), 0.0);
    out_color = vec4(tint.color.rgb * (0.3 + 0.7 * intensity), tint.color.a);
}

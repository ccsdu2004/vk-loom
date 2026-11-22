#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float intensity = max(dot(normal, light), 0.0);
    const vec3 base = vec3(0.25, 0.65, 0.9);
    out_color = vec4(base * (0.2 + 0.8 * intensity), 1.0);
}

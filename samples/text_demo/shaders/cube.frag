#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float diffuse = max(dot(normal, light), 0.0);
    const vec3 color = vec3(0.28, 0.55, 0.9) * (0.22 + 0.78 * diffuse);
    out_color = vec4(color, 1.0);
}

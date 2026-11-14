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
    const float diffuse = max(dot(normal, light), 0.0);
    const float rim = pow(1.0 - max(normal.z, 0.0), 2.0);
    out_color = vec4(tint.color.rgb * (0.25 + 0.75 * diffuse) +
                         0.08 * rim,
                     tint.color.a);
}

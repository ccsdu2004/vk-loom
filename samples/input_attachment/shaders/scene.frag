#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 2) in vec2 v_uv;

layout(set = 0, binding = 3) uniform sampler2D albedo;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float intensity = max(dot(normal, light), 0.0);
    const vec3 albedo_color = texture(albedo, v_uv).rgb;
    out_color = vec4(albedo_color * (0.25 + 0.75 * intensity), 1.0);
}

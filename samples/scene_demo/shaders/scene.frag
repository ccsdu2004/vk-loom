#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(frag_normal);
    const vec3 light_a = normalize(vec3(-0.4, 0.9, 0.5));
    const vec3 light_b = normalize(vec3(0.7, 0.3, -0.6));
    const float diffuse =
        max(dot(normal, light_a), 0.0) * 0.8 +
        max(dot(normal, light_b), 0.0) * 0.35;
    vec3 color = tint.color.rgb * (0.14 + diffuse);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}


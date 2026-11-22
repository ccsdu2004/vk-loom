#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 normal = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.4, 0.9, 0.5));
    float diffuse = max(dot(normal, light), 0.0);
    vec3 color = tint.color.rgb * (0.18 + 0.88 * diffuse);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, tint.color.a);
}

#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;

layout(set = 0, binding = 0) uniform sampler2D albedo_texture;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.45, 0.88, 0.45));
    float diffuse = max(dot(n, light), 0.0);
    vec4 albedo = texture(albedo_texture, frag_uv) * tint.color;
    vec3 color = albedo.rgb * (0.18 + 0.90 * diffuse);
    out_color = vec4(color, 1.0);
}

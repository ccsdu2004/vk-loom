#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;

layout(set = 0, binding = 5) uniform sampler2D albedo_texture;

layout(set = 0, binding = 6) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.45, 0.9, 0.45));
    float diffuse = max(dot(n, light), 0.0);
    vec3 albedo = texture(albedo_texture, frag_uv * 4.0).rgb *
                  tint.color.rgb;
    vec3 color = albedo * (0.20 + 0.90 * diffuse);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}

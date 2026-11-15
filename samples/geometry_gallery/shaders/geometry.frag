#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;
layout(location = 2) in vec3 frag_world;

layout(set = 0, binding = 0) uniform sampler2D albedo_texture;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(set = 0, binding = 4) uniform UvParams {
    vec4 scale;
} uv_params;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.45, 0.85, 0.55));
    float diffuse = max(dot(n, light), 0.0);
    vec3 texel = texture(albedo_texture,
                         frag_uv * uv_params.scale.x).rgb;
    vec3 pattern = mix(vec3(0.42), texel, 0.78);
    vec4 albedo = vec4(pattern, 1.0) * tint.color;
    vec3 color = albedo.rgb * (0.22 + 0.88 * diffuse);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, albedo.a);
}

#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;
layout(location = 2) in vec2 frag_uv;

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
    vec3 light = normalize(vec3(-0.4, 0.9, 0.5));
    float diffuse = max(dot(n, light), 0.0);
    float rim = pow(1.0 - max(dot(n, normalize(vec3(0.0, 2.5, 8.0) -
                                                frag_world)), 0.0), 3.0);
    vec3 texel = texture(albedo_texture,
                         frag_uv * uv_params.scale.x).rgb;
    vec3 texture_color = mix(vec3(0.35), texel, 0.72);
    vec3 color = tint.color.rgb * texture_color *
                 (0.18 + 0.82 * diffuse) + rim * 0.08;
    out_color = vec4(color, 1.0);
}

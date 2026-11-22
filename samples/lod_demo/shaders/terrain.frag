#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;
layout(location = 2) in vec2 frag_uv;

layout(set = 0, binding = 0) uniform sampler2D detail_texture;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.45, 0.9, 0.35));
    float diffuse = max(dot(n, light), 0.0);
    float slope = clamp(n.y, 0.0, 1.0);

    vec3 low = vec3(0.18, 0.34, 0.16);
    vec3 high = vec3(0.52, 0.48, 0.30);
    vec3 rock = vec3(0.36, 0.34, 0.31);
    float t = smoothstep(-1.0, 3.0, frag_world.y);
    vec3 albedo = mix(low, high, t);
    albedo = mix(rock, albedo, smoothstep(0.45, 0.85, slope));
    vec3 detail = texture(detail_texture, frag_uv * 9.0).rgb;
    albedo *= mix(vec3(1.0), detail * 1.35, 0.48);

    vec3 color = albedo * (0.22 + 0.88 * diffuse);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}

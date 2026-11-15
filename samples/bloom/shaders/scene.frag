#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(set = 0, binding = 4) uniform Emissive {
    vec4 color_intensity;
} emissive;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light_dir = normalize(vec3(-0.45, 0.85, 0.55));
    float diffuse = max(dot(n, light_dir), 0.0);

    vec3 color = tint.color.rgb * (0.16 + 0.84 * diffuse);
    color += emissive.color_intensity.rgb * emissive.color_intensity.w;
    out_color = vec4(color, 1.0);
}

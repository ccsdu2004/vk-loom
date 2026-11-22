#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;
layout(location = 2) in vec3 frag_world;

layout(set = 0, binding = 0) uniform sampler2D earth_texture;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 light = normalize(vec3(-0.8, 0.4, 0.45));
    float diffuse = max(dot(n, light), 0.0);
    float rim = pow(1.0 - max(dot(n, normalize(vec3(0.0, 0.0, 5.0) -
                                                frag_world)), 0.0), 2.0);
    vec3 albedo = texture(earth_texture, frag_uv).rgb;
    vec3 color = albedo * (0.08 + 0.92 * diffuse) + rim * 0.08;
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}

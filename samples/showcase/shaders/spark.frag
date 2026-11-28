#version 450

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_color;

layout(set = 0, binding = 2) uniform SoftParams {
    vec4 params;
} soft;

layout(set = 0, binding = 3) uniform sampler2D particle_texture;
layout(set = 0, binding = 4) uniform sampler2D scene_depth;

layout(location = 0) out vec4 out_color;

void main() {
    const vec4 texel = texture(particle_texture, frag_uv);
    const float alpha = texel.a * frag_color.a;
    if (alpha < 0.005) {
        discard;
    }
    out_color = vec4(frag_color.rgb * texel.rgb, alpha);
}

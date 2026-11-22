#version 450

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_color;

layout(set = 0, binding = 0) uniform sampler2D sprite_texture;

layout(location = 0) out vec4 out_color;

void main() {
    vec2 p = frag_uv * 2.0 - 1.0;
    float radius = length(p);
    if (radius > 1.0) {
        discard;
    }
    vec4 sprite = texture(sprite_texture, frag_uv);
    float alpha = sprite.a * smoothstep(1.0, 0.78, radius);
    vec3 color = sprite.rgb * frag_color.rgb *
                 (0.75 + 0.25 * (1.0 - radius));
    out_color = vec4(color, frag_color.a * alpha);
}

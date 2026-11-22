#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D glyphs;
layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

void main() {
    const float coverage = texture(glyphs, v_uv).r;
    out_color = vec4(tint.color.rgb, tint.color.a * coverage);
}

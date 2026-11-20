#version 450

layout(binding = 0) uniform sampler2D in_texture;
layout(location = 0) out vec4 out_color;

void main() {
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(in_texture, 0));
    out_color = texture(in_texture, uv);
}

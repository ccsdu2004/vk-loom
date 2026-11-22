#version 450

layout(binding = 0) uniform sampler2D textures[2];
layout(location = 0) out vec4 out_color;

void main() {
    ivec2 size = textureSize(textures[0], 0);
    vec2 uv = gl_FragCoord.xy / vec2(size);
    out_color = vec4(texture(textures[0], uv).r,
                     texture(textures[1], uv).g, 0.0, 1.0);
}

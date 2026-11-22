#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D source_color;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    out_color = vec4(texture(source_color, uv).rgb, 1.0);
}

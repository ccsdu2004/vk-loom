#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform samplerBuffer palette;

void main() {
    const int index = int(clamp(floor(v_uv.x * 4.0), 0.0, 3.0));
    out_color = texelFetch(palette, index);
}

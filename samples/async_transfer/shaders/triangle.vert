#version 450

layout(location = 0) in vec3 in_position;
layout(location = 0) out vec2 out_uv;

void main() {
    vec2 position = in_position.xy * 1.8;
    out_uv = position * 0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}

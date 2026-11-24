#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;

layout(set = 0, binding = 1) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec2 frag_uv;
layout(location = 1) out vec4 frag_color;

void main() {
    gl_Position = camera.view_projection * vec4(in_position, 1.0);
    frag_uv = in_uv;
    frag_color = in_color;
}

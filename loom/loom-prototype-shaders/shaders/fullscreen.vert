#version 450

// Fullscreen triangle/quad vertex shader. Expects a clip-space triangle or quad
// mesh with position (location 0, vec3) and uv (location 1, vec2); the
// loom-effex fullscreenQuad() mesh matches this layout.

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;

layout(location = 0) out vec2 v_uv;

void main() {
    gl_Position = vec4(in_position, 1.0);
    v_uv = in_uv;
}

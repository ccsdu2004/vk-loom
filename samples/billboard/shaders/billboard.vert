#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 3) in vec4 in_center_size;
layout(location = 4) in vec4 in_color;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 3) uniform CameraBasis {
    vec4 right;
    vec4 up;
} basis;

layout(location = 0) out vec2 frag_uv;
layout(location = 1) out vec4 frag_color;

void main() {
    vec3 world = in_center_size.xyz +
                 basis.right.xyz * in_position.x * in_center_size.w +
                 basis.up.xyz * in_position.z * in_center_size.w;
    gl_Position = camera.view_projection * vec4(world, 1.0);
    frag_uv = in_uv;
    frag_color = in_color;
}

#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

void main() {
    const vec3 expanded =
        in_position + normalize(in_normal) * 0.015;
    gl_Position =
        camera.view_projection * transform.world * vec4(expanded, 1.0);
}

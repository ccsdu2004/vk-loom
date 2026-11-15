#version 450

layout(location = 0) in vec3 in_position;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 frag_world;

void main() {
    vec4 world = transform.model * vec4(in_position, 1.0);
    vec4 clip = camera.view_projection * world;
    frag_world = world.xyz;
    gl_Position = clip;
}

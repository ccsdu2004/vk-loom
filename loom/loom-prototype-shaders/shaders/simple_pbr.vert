#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec2 v_uv;
layout(location = 2) out vec3 v_world_position;

void main() {
    const vec4 world_position = transform.world * vec4(in_position, 1.0);
    gl_Position = camera.view_projection * world_position;
    v_normal = mat3(transform.world) * in_normal;
    v_uv = in_uv;
    v_world_position = world_position.xyz;
}

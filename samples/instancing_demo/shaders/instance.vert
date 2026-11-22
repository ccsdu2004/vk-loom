#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 3) in vec4 in_instance_row0;
layout(location = 4) in vec4 in_instance_row1;
layout(location = 5) in vec4 in_instance_row2;
layout(location = 6) in vec4 in_instance_row3;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec3 v_world_position;

void main() {
    const mat4 instance = mat4(in_instance_row0, in_instance_row1,
                               in_instance_row2, in_instance_row3);
    const mat4 world = transform.world * instance;
    const vec4 world_position = world * vec4(in_position, 1.0);
    gl_Position = camera.view_projection * world_position;
    v_normal = mat3(world) * in_normal;
    v_world_position = world_position.xyz;
}

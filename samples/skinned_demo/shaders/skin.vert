#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in uvec4 in_joints;
layout(location = 4) in vec4 in_weights;

layout(set = 0, binding = 0) uniform Joints {
    mat4 matrices[128];
} joints;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec3 v_world_position;
layout(location = 2) out vec2 v_uv;

void main() {
    const mat4 skin =
        in_weights.x * joints.matrices[in_joints.x] +
        in_weights.y * joints.matrices[in_joints.y] +
        in_weights.z * joints.matrices[in_joints.z] +
        in_weights.w * joints.matrices[in_joints.w];
    const vec4 world_position =
        transform.world * skin * vec4(in_position, 1.0);
    gl_Position = camera.view_projection * world_position;
    v_uv = in_uv;
    v_normal = mat3(transform.world * skin) * in_normal;
    v_world_position = world_position.xyz;
}
